#include "backend/NowPlaying.h"

#include <windows.h>
#include <shcore.h>
#include <wincodec.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <optional>

namespace rs::backend {
namespace {

using namespace std::chrono_literals;
namespace media = winrt::Windows::Media::Control;
using Manager = media::GlobalSystemMediaTransportControlsSessionManager;
using Session = media::GlobalSystemMediaTransportControlsSession;
using Status = media::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

// A player that stopped responding must not hold the reader.
template <typename Operation>
auto Finish(const Operation& operation) {
    if (operation.wait_for(3s) != winrt::Windows::Foundation::AsyncStatus::Completed) {
        operation.Cancel();
        throw winrt::hresult_error(E_FAIL);
    }
    return operation.GetResults();
}

bool Playing(const Session& session) {
    const auto info = session.GetPlaybackInfo();
    return info && info.PlaybackStatus() == Status::Playing;
}

Session Choose(const Manager& manager, bool anyPlayer) {
    Session spotify{nullptr}, other{nullptr};
    for (const auto& session : manager.GetSessions()) {
        Session& slot = IsSpotifySource(session.SourceAppUserModelId()) ? spotify : other;
        if (!slot || (!Playing(slot) && Playing(session))) slot = session;
    }
    if (!anyPlayer) return spotify;
    if (spotify && (Playing(spotify) || !other || !Playing(other))) return spotify;
    return other;
}

std::shared_ptr<const CoverArt> ReadCover(const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& reference,
                                          bool spotify) {
    if (!reference) return nullptr;
    const auto source = Finish(reference.OpenReadAsync());
    winrt::com_ptr<IStream> stream;
    winrt::check_hresult(CreateStreamOverRandomAccessStream(winrt::get_unknown(source), IID_PPV_ARGS(stream.put())));
    const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    winrt::check_hresult(factory->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    winrt::check_hresult(decoder->GetFrame(0, frame.put()));
    UINT width = 0, height = 0;
    winrt::check_hresult(frame->GetSize(&width, &height));
    if (width == 0 || height == 0 || width > 8192 || height > 8192) return nullptr;

    // Square from the middle. Spotify hands Windows a 300 px picture with the
    // cover on top and its own logo below, so take only the cover.
    const int side = static_cast<int>(std::min(width, height));
    WICRect crop{(static_cast<int>(width) - side) / 2, (static_cast<int>(height) - side) / 2, side, side};
    if (spotify && width == 300 && height == 300) crop = WICRect{33, 0, 234, 234};
    winrt::com_ptr<IWICBitmapClipper> clipper;
    winrt::check_hresult(factory->CreateBitmapClipper(clipper.put()));
    winrt::check_hresult(clipper->Initialize(frame.get(), &crop));

    const UINT target = static_cast<UINT>(std::min(crop.Width, 320));
    winrt::com_ptr<IWICBitmapScaler> scaler;
    winrt::check_hresult(factory->CreateBitmapScaler(scaler.put()));
    winrt::check_hresult(scaler->Initialize(clipper.get(), target, target, WICBitmapInterpolationModeFant));
    winrt::com_ptr<IWICFormatConverter> converter;
    winrt::check_hresult(factory->CreateFormatConverter(converter.put()));
    winrt::check_hresult(converter->Initialize(scaler.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                               nullptr, 0.0, WICBitmapPaletteTypeCustom));
    auto cover = std::make_shared<CoverArt>();
    cover->width = cover->height = static_cast<int>(target);
    cover->bgra.resize(static_cast<std::size_t>(target) * target * 4);
    winrt::check_hresult(converter->CopyPixels(nullptr, target * 4, static_cast<UINT>(cover->bgra.size()), cover->bgra.data()));
    cover->color = HighlightColor(cover->bgra);
    return cover;
}

// Turns what the player reports into one snapshot, remembering the last song.
class Poller {
public:
    NowPlaying Poll(bool anyPlayer) {
        if (!manager_) manager_ = Finish(Manager::RequestAsync());
        const auto session = Choose(manager_, anyPlayer);
        if (!session) { last_ = {}; return last_; }
        const auto properties = Finish(session.TryGetMediaPropertiesAsync());
        const auto now = NowPlaying::Clock::now();
        NowPlaying next;
        next.title = properties.Title();
        next.artist = properties.Artist();
        next.active = !next.title.empty();
        if (!next.active) { last_ = {}; return last_; }
        next.playing = Playing(session);
        const bool sameSong = last_.active && last_.title == next.title && last_.artist == next.artist;
        next.changedAt = sameSong ? last_.changedAt : now;

        const auto timeline = session.GetTimelineProperties();
        const auto seconds = [](auto span) { return std::chrono::duration<double>(span).count(); };
        next.duration = std::max(0.0, seconds(timeline.EndTime() - timeline.StartTime()));
        next.position = std::max(0.0, seconds(timeline.Position() - timeline.StartTime()));
        // Players report a position now and then, with the time it was true.
        const double age = seconds(winrt::clock::now() - timeline.LastUpdatedTime());
        if (age >= 0.0 && age < 3600.0) {
            next.sampledAt = now - std::chrono::duration_cast<NowPlaying::Clock::duration>(std::chrono::duration<double>(age));
        } else {
            const bool moved = !sameSong || next.position != reported_ || next.playing != last_.playing;
            next.sampledAt = moved ? now : last_.sampledAt;
        }
        reported_ = next.position;

        // The picture often arrives a moment after the title, so look again shortly.
        if (!sameSong) coverReads_ = 0;
        next.cover = sameSong ? last_.cover : nullptr;
        if (coverReads_ < 4) {
            ++coverReads_;
            try {
                auto cover = ReadCover(properties.Thumbnail(), IsSpotifySource(session.SourceAppUserModelId()));
                if (cover && (!next.cover || cover->bgra != next.cover->bgra)) next.cover = std::move(cover);
            } catch (const winrt::hresult_error&) {}
        }
        last_ = next;
        return next;
    }
    void Reset() { manager_ = nullptr; last_ = {}; }

private:
    Manager manager_{nullptr};
    NowPlaying last_;
    double reported_ = 0.0;
    int coverReads_ = 0;
};

}  // namespace

NowPlayingReader& NowPlayingReader::Instance() {
    static NowPlayingReader instance;
    return instance;
}

NowPlayingReader::~NowPlayingReader() { Shutdown(); }

NowPlaying NowPlayingReader::Current(bool anyPlayer) {
    std::lock_guard lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    const bool asleep = now >= wantedUntil_ || anyPlayer != anyPlayer_;
    wantedUntil_ = now + 3s;
    anyPlayer_ = anyPlayer;
    if (!thread_.joinable() && !stopping_) thread_ = std::thread([this] { Run(); });
    if (asleep) wake_.notify_all();
    return current_;
}

void NowPlayingReader::Shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void NowPlayingReader::Run() {
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        std::optional<Poller> poller(std::in_place);
        std::unique_lock lock(mutex_);
        while (!stopping_) {
            if (std::chrono::steady_clock::now() >= wantedUntil_) {
                current_ = {};
                poller->Reset();
                wake_.wait(lock, [this] { return stopping_ || std::chrono::steady_clock::now() < wantedUntil_; });
                continue;
            }
            const bool anyPlayer = anyPlayer_;
            lock.unlock();
            NowPlaying next;
            auto pause = 500ms;
            try {
                next = poller->Poll(anyPlayer);
            } catch (...) {
                poller->Reset();  // the player closed, or Windows has no media controls
                pause = 3000ms;
            }
            lock.lock();
            current_ = std::move(next);
            wake_.wait_for(lock, pause, [&] { return stopping_ || anyPlayer != anyPlayer_; });
        }
    }
    if (SUCCEEDED(apartment)) CoUninitialize();
}

}  // namespace rs::backend
