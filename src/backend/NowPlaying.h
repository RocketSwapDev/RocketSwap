// The song a media player is reporting to Windows, read through the same system
// media controls as the Windows volume flyout. Needs no account, key or network.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cwctype>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace rs::backend {

struct CoverArt {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bgra;
    std::uint32_t color = 0xFFFFFF;  // readable highlight color, 0xRRGGBB
};

struct NowPlaying {
    using Clock = std::chrono::steady_clock;

    bool active = false;  // a player has a song loaded
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    double position = 0.0;  // seconds, at `sampledAt`
    double duration = 0.0;  // 0 when the player does not report one
    Clock::time_point sampledAt{};
    Clock::time_point changedAt{};  // when this song first appeared
    std::shared_ptr<const CoverArt> cover;

    double PositionAt(Clock::time_point now) const {
        const double elapsed = playing ? std::chrono::duration<double>(now - sampledAt).count() : 0.0;
        const double value = std::max(0.0, position + std::max(0.0, elapsed));
        return duration > 0.0 ? std::min(value, duration) : value;
    }
};

// Stands in for a song while nothing is playing, so the card can still be set up.
inline NowPlaying SampleSong() {
    static const auto opened = NowPlaying::Clock::now();
    NowPlaying song;
    song.active = song.playing = true;
    song.title = L"Your song title";
    song.artist = L"Artist name";
    song.duration = 214.0;
    song.sampledAt = NowPlaying::Clock::now();
    song.position = std::fmod(73.0 + std::chrono::duration<double>(song.sampledAt - opened).count(), song.duration);
    song.changedAt = opened;
    return song;
}

inline bool IsSpotifySource(std::wstring_view source) {
    constexpr std::wstring_view name = L"spotify";
    return std::search(source.begin(), source.end(), name.begin(), name.end(), [](wchar_t a, wchar_t b) {
               return std::towlower(a) == b;
           }) != source.end();
}

inline std::wstring SongTime(double seconds) {
    const long long total = std::max(0LL, static_cast<long long>(std::isfinite(seconds) ? seconds : 0.0));
    const auto two = [](long long value) { return (value < 10 ? L"0" : L"") + std::to_wstring(value); };
    if (total >= 3600)
        return std::to_wstring(total / 3600) + L":" + two(total / 60 % 60) + L":" + two(total % 60);
    return std::to_wstring(total / 60) + L":" + two(total % 60);
}

// The most vivid color of a picture, bright enough to read on a dark card.
// Black and white covers give a light gray.
inline std::uint32_t HighlightColor(const std::vector<std::uint8_t>& bgra) {
    struct Bin { double weight = 0.0, r = 0.0, g = 0.0, b = 0.0; };
    std::array<Bin, 12> bins{};
    std::size_t samples = 0;
    for (std::size_t i = 0; i + 3 < bgra.size(); i += 16) {
        ++samples;
        const double b = bgra[i] / 255.0, g = bgra[i + 1] / 255.0, r = bgra[i + 2] / 255.0;
        const double high = std::max({r, g, b}), chroma = high - std::min({r, g, b});
        if (chroma < 0.12) continue;
        double hue = high == r ? (g - b) / chroma : high == g ? 2.0 + (b - r) / chroma : 4.0 + (r - g) / chroma;
        if (hue < 0.0) hue += 6.0;
        auto& bin = bins[static_cast<std::size_t>(hue * 2.0) % bins.size()];
        const double weight = chroma * chroma;
        bin.weight += weight;
        bin.r += r * weight; bin.g += g * weight; bin.b += b * weight;
    }
    const auto& best = *std::max_element(bins.begin(), bins.end(),
                                         [](const Bin& a, const Bin& b) { return a.weight < b.weight; });
    if (samples == 0 || best.weight < 0.002 * static_cast<double>(samples)) return 0xE6E6EA;
    double r = best.r / best.weight, g = best.g / best.weight, b = best.b / best.weight;
    const double lift = 0.92 / std::max({r, g, b});
    r *= lift; g *= lift; b *= lift;
    // Deep blues and purples stay dark at full brightness, so mix in white.
    const double light = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    const double white = light < 0.5 ? (0.5 - light) / (1.0 - light) : 0.0;
    const auto channel = [&](double value) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(value + (1.0 - value) * white, 0.0, 1.0) * 255.0));
    };
    return channel(r) << 16 | channel(g) << 8 | channel(b);
}

// Reads the current song on its own thread, and only while something wants it.
class NowPlayingReader {
public:
    static NowPlayingReader& Instance();
    ~NowPlayingReader();

    // Keeps the reader running for the next few seconds and returns the newest song.
    NowPlaying Current(bool anyPlayer);
    void Shutdown();

private:
    NowPlayingReader() = default;
    void Run();

    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread thread_;
    bool stopping_ = false;
    bool anyPlayer_ = false;
    std::chrono::steady_clock::time_point wantedUntil_{};
    NowPlaying current_;
};

}  // namespace rs::backend
