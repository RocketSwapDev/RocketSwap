#include "app/SpotifyCard.h"

#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace rs::app {
namespace {

using Microsoft::WRL::ComPtr;

constexpr float kFarRight = 100000.0f;
constexpr float kGap = 48.0f;         // between the two copies of a scrolling title
constexpr double kScrollPause = 2.5;  // seconds a long title rests before it scrolls
constexpr float kScrollSpeed = 28.0f;

D2D1_COLOR_F Rgb(std::uint32_t rgb, float alpha) { return D2D1::ColorF(rgb, alpha); }

std::uint32_t Scaled(std::uint32_t rgb, float by) {
    const auto channel = [&](int shift) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(static_cast<float>(rgb >> shift & 255) * by, 0.0f, 255.0f))) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}

// 0 black to 1 white, as the eye weighs the channels.
float Lightness(std::uint32_t rgb) {
    return (0.2126f * (rgb >> 16 & 255) + 0.7152f * (rgb >> 8 & 255) + 0.0722f * (rgb & 255)) / 255.0f;
}

float EaseOut(double t) {
    const double left = 1.0 - std::clamp(t, 0.0, 1.0);
    return static_cast<float>(1.0 - left * left * left);
}

}  // namespace

struct SpotifyCard::Parts {
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IDWriteFactory> write;
    ComPtr<IDWriteFontCollection1> fonts;
    ComPtr<IWICBitmap> surface;
    ComPtr<ID2D1RenderTarget> target;
    std::shared_ptr<const backend::CoverArt> coverSource;
    ComPtr<ID2D1Bitmap> cover;
    int width = 0, height = 0, coverSize = 0;
    float scale = 1.0f;

    void LoadFonts(const std::filesystem::path& folder) {
        // Falls back to the Windows UI font when the bundled one can't be used.
        ComPtr<IDWriteFactory5> factory;
        ComPtr<IDWriteFontSetBuilder1> builder;
        if (FAILED(write.As(&factory)) || FAILED(factory->CreateFontSetBuilder(&builder))) return;
        for (const wchar_t* name : {L"Geist-Regular.ttf", L"Geist-SemiBold.ttf"}) {
            ComPtr<IDWriteFontFile> file;
            if (FAILED(factory->CreateFontFileReference((folder / name).c_str(), nullptr, &file)) ||
                FAILED(builder->AddFontFile(file.Get()))) return;
        }
        ComPtr<IDWriteFontSet> set;
        if (FAILED(builder->CreateFontSet(&set)) ||
            FAILED(factory->CreateFontCollectionFromFontSet(set.Get(), &fonts))) fonts.Reset();
    }

    ComPtr<IDWriteTextLayout> Text(const std::wstring& text, float size, bool strong) const {
        ComPtr<IDWriteTextFormat> format;
        ComPtr<IDWriteTextLayout> layout;
        if (FAILED(write->CreateTextFormat(fonts ? L"Geist" : L"Segoe UI", fonts.Get(),
                                           strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &format)))
            return nullptr;
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        // A fixed line keeps rows in place when a title uses another script's font.
        format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, size * 1.3f, size * 1.0f);
        write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), kFarRight, size * 1.3f, &layout);
        return layout;
    }

    static float Width(const ComPtr<IDWriteTextLayout>& layout) {
        DWRITE_TEXT_METRICS metrics{};
        return layout && SUCCEEDED(layout->GetMetrics(&metrics)) ? std::ceil(metrics.widthIncludingTrailingWhitespace) : 0.0f;
    }

    bool Resize(int w, int h, float s) {
        if (target && w == width && h == height && s == scale) return true;
        target.Reset(); surface.Reset(); cover.Reset(); coverSource.reset();
        if (FAILED(wic->CreateBitmap(static_cast<UINT>(w), static_cast<UINT>(h), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapCacheOnLoad, &surface))) return false;
        const auto properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f * s, 96.0f * s);
        if (FAILED(d2d->CreateWicBitmapRenderTarget(surface.Get(), properties, &target))) return false;
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        width = w; height = h; scale = s;
        return true;
    }

    ComPtr<ID2D1SolidColorBrush> Brush(const D2D1_COLOR_F& color) const {
        ComPtr<ID2D1SolidColorBrush> brush;
        target->CreateSolidColorBrush(color, &brush);
        return brush;
    }

    ComPtr<ID2D1LinearGradientBrush> Gradient(float left, float right, const std::vector<D2D1_GRADIENT_STOP>& stops) const {
        ComPtr<ID2D1GradientStopCollection> collection;
        ComPtr<ID2D1LinearGradientBrush> brush;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), &collection)))
            target->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(left, 0.0f), D2D1::Point2F(right, 0.0f)), collection.Get(), &brush);
        return brush;
    }

    void Round(const D2D1_RECT_F& rect, float radius, ID2D1Brush* brush) const {
        if (brush) target->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush);
    }

    void DrawCover(const D2D1_RECT_F& box, float radius, const std::shared_ptr<const backend::CoverArt>& art, float alpha) {
        const int pixels = static_cast<int>(std::lround((box.right - box.left) * scale));
        if (art != coverSource || pixels != coverSize) {
            cover.Reset(); coverSource = art; coverSize = pixels;
            ComPtr<IWICBitmap> source;
            ComPtr<IWICBitmapScaler> scaler;
            if (art && SUCCEEDED(wic->CreateBitmapFromMemory(static_cast<UINT>(art->width), static_cast<UINT>(art->height),
                                                            GUID_WICPixelFormat32bppPBGRA, static_cast<UINT>(art->width * 4),
                                                            static_cast<UINT>(art->bgra.size()),
                                                            const_cast<BYTE*>(art->bgra.data()), &source)) &&
                SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                SUCCEEDED(scaler->Initialize(source.Get(), static_cast<UINT>(pixels), static_cast<UINT>(pixels), WICBitmapInterpolationModeFant)))
                target->CreateBitmapFromWicBitmap(scaler.Get(), nullptr, &cover);
        }
        if (!cover) {
            Round(box, radius, Brush(Rgb(0xFFFFFF, 0.08f * alpha)).Get());
            // A plain music note where the cover would be.
            const float u = (box.right - box.left) / 24.0f;
            const auto note = Brush(Rgb(0xFFFFFF, 0.45f * alpha));
            const auto at = [&](float x, float y) { return D2D1::Point2F(box.left + x * u, box.top + y * u); };
            target->DrawLine(at(10.5f, 16.0f), at(10.5f, 7.0f), note.Get(), 1.5f * u);
            target->DrawLine(at(10.5f, 7.7f), at(16.5f, 6.5f), note.Get(), 1.5f * u);
            target->DrawLine(at(16.5f, 15.0f), at(16.5f, 5.8f), note.Get(), 1.5f * u);
            target->FillEllipse(D2D1::Ellipse(at(8.9f, 16.0f), 2.3f * u, 2.0f * u), note.Get());
            target->FillEllipse(D2D1::Ellipse(at(14.9f, 15.0f), 2.3f * u, 2.0f * u), note.Get());
            return;
        }
        ComPtr<ID2D1BitmapBrush> brush;
        if (FAILED(target->CreateBitmapBrush(cover.Get(), &brush))) return;
        const auto size = cover->GetSize();
        brush->SetTransform(D2D1::Matrix3x2F::Scale((box.right - box.left) / size.width, (box.bottom - box.top) / size.height) *
                            D2D1::Matrix3x2F::Translation(box.left, box.top));
        brush->SetOpacity(alpha);
        Round(box, radius, brush.Get());
    }

    // Text that fits stays still. Longer text scrolls and fades at both edges.
    bool DrawLine(const ComPtr<IDWriteTextLayout>& layout, float left, float right, float top, std::uint32_t color,
                  float alpha, double seconds, bool shadow, float shift = 0.0f) const {
        const float room = right - left, length = Width(layout);
        if (!layout || room <= 4.0f) return false;
        const bool scrolls = length > room;
        float offset = 0.0f;
        if (scrolls) {
            const float travel = length + kGap;
            const double cycle = kScrollPause + travel / kScrollSpeed;
            offset = static_cast<float>(std::max(0.0, std::fmod(std::max(0.0, seconds), cycle) - kScrollPause)) * kScrollSpeed;
        }
        const auto paint = [&](std::uint32_t rgb, float strength, float dx, float dy) {
            ComPtr<ID2D1Brush> brush;
            if (scrolls) {
                const float fade = std::min(14.0f / room, 0.4f);
                const float start = offset > 0.0f ? 0.0f : strength;
                Gradient(left, right, {{0.0f, Rgb(rgb, start)}, {fade, Rgb(rgb, strength)},
                                       {1.0f - fade, Rgb(rgb, strength)}, {1.0f, Rgb(rgb, 0.0f)}}).As(&brush);
            } else Brush(Rgb(rgb, strength)).As(&brush);
            if (!brush) return;
            dx += shift;  // a new song slides in without changing what fits
            target->PushAxisAlignedClip(D2D1::RectF(left - 1.0f, top - 4.0f, right + shift + 1.0f, top + 40.0f), D2D1_ANTIALIAS_MODE_ALIASED);
            target->DrawTextLayout(D2D1::Point2F(left - offset + dx, top + dy), layout.Get(), brush.Get());
            if (scrolls) target->DrawTextLayout(D2D1::Point2F(left - offset + length + kGap + dx, top + dy), layout.Get(), brush.Get());
            target->PopAxisAlignedClip();
        };
        if (shadow) {
            for (const auto& [dx, dy] : {std::pair{0.0f, 1.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 2.0f}})
                paint(0x000000, 0.38f * alpha, dx, dy);
        }
        paint(color, alpha, 0.0f, 0.0f);
        return scrolls;
    }

    void DrawBars(float left, float bottom, std::uint32_t color, bool playing, double seconds, float alpha) const {
        const auto brush = Brush(Rgb(color, alpha));
        constexpr double speed[] = {5.3, 7.1, 6.1};
        for (int i = 0; i < 3; ++i) {
            const float level = playing ? 0.3f + 0.7f * static_cast<float>(std::abs(std::sin(seconds * speed[i] * 0.5 + i * 1.3))) : 0.25f;
            const float x = left + static_cast<float>(i) * 4.5f;
            Round(D2D1::RectF(x, bottom - 12.0f * level, x + 2.5f, bottom), 1.25f, brush.Get());
        }
    }

    void DrawProgress(float left, float right, float top, float height2, float fraction, std::uint32_t color, const D2D1_COLOR_F& track) const {
        const float radius = height2 * 0.5f;
        Round(D2D1::RectF(left, top, right, top + height2), radius, Brush(track).Get());
        const float width2 = (right - left) * std::clamp(fraction, 0.0f, 1.0f);
        if (width2 > 0.5f)
            Round(D2D1::RectF(left, top, left + std::max(width2, height2), top + height2), radius, Brush(Rgb(color, 1.0f)).Get());
    }
};

SpotifyCard::SpotifyCard(const std::filesystem::path& fonts) : parts_(std::make_unique<Parts>()) {
    auto& p = *parts_;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, p.d2d.GetAddressOf())) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&p.wic))) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(p.write.GetAddressOf())))) {
        parts_.reset();
        return;
    }
    p.LoadFonts(fonts);
}

SpotifyCard::~SpotifyCard() = default;

bool SpotifyCard::Draw(const backend::NowPlaying& song, const SpotifyOverlaySettings& settings, float scale,
                       double seconds, CardImage& image, float handles) {
    if (!parts_) return false;
    auto& p = *parts_;
    using S = SpotifyOverlaySettings;
    const auto now = backend::NowPlaying::Clock::now();
    const double sinceChange = std::chrono::duration<double>(now - song.changedAt).count();
    const float enter = EaseOut(sinceChange / 0.45);  // a new song slides in
    const double scroll = sinceChange;
    const std::uint32_t coverColor = song.cover ? song.cover->color : 0xE6E6EA;
    std::uint32_t color = settings.color == S::SpotifyGreen ? 0x1ED760
                        : settings.color == S::White ? 0xFFFFFF
                        : settings.color == S::CustomColor ? settings.customColor : coverColor;
    const std::uint32_t backdrop = settings.backdrop == S::CoverBackdrop ? Scaled(coverColor, 0.3f)
                                 : settings.backdrop == S::Light ? 0xF4F4F6
                                 : settings.backdrop == S::CustomBackdrop ? settings.customBackdrop : 0x0E0E11;
    const float opacity = settings.style == S::TextOnly ? 0.0f : settings.background;
    const bool light = opacity >= 0.4f && Lightness(backdrop) > 0.55f;
    // Bright highlights would vanish on a light card. A custom color stays exactly as picked.
    if (light && settings.color != S::CustomColor && Lightness(color) > 0.38f) color = Scaled(color, 0.38f / Lightness(color));
    const std::uint32_t text = settings.customText ? settings.customTextColor : light ? 0x111114 : 0xFFFFFF;
    const float soft = opacity < 0.4f ? 0.88f : 0.7f;  // artist and times
    const std::uint32_t line = light ? 0x000000 : 0xFFFFFF;
    const bool card = settings.style == S::Card, compact = settings.style == S::Compact;
    const bool artist = settings.showArtist && !song.artist.empty();
    const bool progress = settings.showProgress && song.duration > 0.0;
    const float fraction = progress ? static_cast<float>(song.PositionAt(now) / song.duration) : 0.0f;

    const auto title = p.Text(song.title, card ? 15.0f : compact ? 13.0f : 17.0f, true);
    const auto by = artist ? p.Text(song.artist, card ? 12.5f : compact ? 11.5f : 13.0f, false) : nullptr;
    const float textWidth = std::max(Parts::Width(title), Parts::Width(by));

    // Sizes at 1080p. Everything below is in these units.
    const float pad = card ? 12.0f : compact ? 8.0f : 4.0f;
    const float height = card ? 84.0f : compact ? 48.0f : 56.0f;
    const float art = settings.showCover && settings.style != S::TextOnly ? height - pad * 2.0f : 0.0f;
    const float bars = settings.showBars ? 11.5f + 12.0f : 0.0f;
    const float textLeft = settings.style == S::TextOnly ? pad + 12.0f : art > 0.0f ? pad + art + (card ? 14.0f : 10.0f) : pad + 6.0f;
    const float endPad = card ? 16.0f : compact ? 14.0f : 6.0f;
    const float width = card ? (art > 0.0f ? 340.0f : 284.0f)
                             : std::clamp(textLeft + textWidth + bars + endPad, compact ? 150.0f : 120.0f, compact ? 320.0f : 400.0f);
    const float textRight = width - endPad;

    const int frame = handles > 0.0f ? static_cast<int>(std::ceil(10.0f * handles)) : 0;
    const int pixelW = static_cast<int>(std::ceil(width * scale)) + frame * 2, pixelH = static_cast<int>(std::ceil(height * scale)) + frame * 2;
    if (!p.Resize(pixelW, pixelH, scale)) return false;
    p.target->BeginDraw();
    p.target->Clear(D2D1::ColorF(0, 0.0f));
    p.target->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(frame) / scale, static_cast<float>(frame) / scale));
    // Clicks fall through empty pixels, so a see-through card needs something to grab.
    if (handles > 0.0f && opacity < 0.3f)
        p.Round(D2D1::RectF(0.0f, 0.0f, width, height), 6.0f, p.Brush(Rgb(0x000000, 0.3f)).Get());
    bool moving = enter < 1.0f || (settings.showBars && song.playing);

    if (settings.style != S::TextOnly) {
        const float radius = card ? 14.0f : height * 0.5f - 10.0f;
        const auto box = D2D1::RectF(0.5f, 0.5f, width - 0.5f, height - 0.5f);
        p.Round(box, radius, p.Brush(Rgb(backdrop, opacity)).Get());
        // A hint of the highlight color behind the cover.
        if (settings.backdrop == S::Dark) p.Round(box, radius, p.Gradient(0.0f, width * 0.75f, {{0.0f, Rgb(color, 0.16f * opacity)},
                                                                                               {1.0f, Rgb(color, 0.0f)}}).Get());
        p.target->DrawRoundedRectangle(D2D1::RoundedRect(box, radius, radius),
                                       p.Brush(Rgb(line, 0.09f * opacity)).Get(), 1.0f);
        if (art > 0.0f) p.DrawCover(D2D1::RectF(pad, pad, pad + art, pad + art), card ? 8.0f : 7.0f, song.cover, enter);
    } else {
        p.Round(D2D1::RectF(pad, 6.0f, pad + 3.0f, height - 6.0f), 1.5f, p.Brush(Rgb(color, 1.0f)).Get());
    }

    if (handles > 0.0f) {
        const float unit = handles / scale;
        p.target->DrawRectangle(D2D1::RectF(0.0f, 0.0f, width, height), p.Brush(Rgb(0xFFFFFF, 0.9f)).Get(), 1.5f * unit);
        for (const auto& corner : {D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(width, 0.0f), D2D1::Point2F(0.0f, height), D2D1::Point2F(width, height)}) {
            // Barely there, but makes the corner easy to catch.
            p.target->FillEllipse(D2D1::Ellipse(corner, 10.0f * unit, 10.0f * unit), p.Brush(Rgb(0x000000, 0.25f)).Get());
            p.target->FillEllipse(D2D1::Ellipse(corner, 6.0f * unit, 6.0f * unit), p.Brush(Rgb(0xFFFFFF, 1.0f)).Get());
        }
    }

    const bool shadow = opacity < 0.5f && Lightness(text) > 0.5f;
    const float slide = (1.0f - enter) * 10.0f;
    const float titleRight = textRight - bars;
    float titleTop = 0.0f, byTop = 0.0f;
    if (card) {
        titleTop = progress ? (artist ? 11.0f : 20.0f) : artist ? 21.0f : 32.0f;
        byTop = titleTop + 21.0f;
    } else if (compact) {
        titleTop = artist ? 7.5f : 15.5f;
        byTop = titleTop + 17.0f;
    } else {
        titleTop = artist ? 6.0f : 16.0f;
        byTop = titleTop + 24.0f;
    }
    moving |= p.DrawLine(title, textLeft, titleRight, titleTop, text, enter, scroll, shadow, slide);
    if (by) moving |= p.DrawLine(by, textLeft, card ? textRight : titleRight, byTop,
                                 text, enter * soft, scroll, shadow, slide);
    if (settings.showBars)
        p.DrawBars(textRight - 11.5f, card ? titleTop + 15.5f : height * 0.5f + 6.0f, color, song.playing, seconds, 1.0f);

    if (progress && card) {
        const auto played = p.Text(backend::SongTime(song.PositionAt(now)), 10.5f, false);
        const auto total = p.Text(backend::SongTime(song.duration), 10.5f, false);
        const float timeWidth = std::max(Parts::Width(total), Parts::Width(played));
        p.DrawLine(played, textLeft, textLeft + timeWidth + 2.0f, 59.0f, text, soft, 0.0, shadow);
        p.DrawLine(total, textRight - Parts::Width(total), textRight + 1.0f, 59.0f, text, soft, 0.0, shadow);
        p.DrawProgress(textLeft + timeWidth + 9.0f, textRight - timeWidth - 9.0f, 64.5f, 3.0f, fraction, color, Rgb(line, 0.16f));
    } else if (progress && compact) {
        p.DrawProgress(textLeft, textRight, height - 5.5f, 2.0f, fraction, color, Rgb(line, 0.14f));
    }

    image.moving = moving;
    image.pad = frame;
    std::fill(std::begin(image.button), std::end(image.button), 0);
    return Copy(image);
}

bool SpotifyCard::DrawHint(const std::wstring& hint, const std::wstring& done, float scale, CardImage& image) {
    if (!parts_) return false;
    auto& p = *parts_;
    const auto text = p.Text(hint, 14.0f, false), label = p.Text(done, 14.0f, true);
    const float height = 48.0f, buttonW = Parts::Width(label) + 32.0f;
    const float width = 20.0f + Parts::Width(text) + 20.0f + buttonW + 8.0f;
    if (!p.Resize(static_cast<int>(std::ceil(width * scale)), static_cast<int>(std::ceil(height * scale)), scale)) return false;
    p.target->BeginDraw();
    p.target->SetTransform(D2D1::Matrix3x2F::Identity());
    p.target->Clear(D2D1::ColorF(0, 0.0f));
    const auto box = D2D1::RectF(0.5f, 0.5f, width - 0.5f, height - 0.5f);
    p.Round(box, 14.0f, p.Brush(Rgb(0x0E0E11, 0.96f)).Get());
    p.target->DrawRoundedRectangle(D2D1::RoundedRect(box, 14.0f, 14.0f), p.Brush(Rgb(0xFFFFFF, 0.14f)).Get(), 1.0f);
    p.DrawLine(text, 20.0f, 22.0f + Parts::Width(text), 15.0f, 0xFFFFFF, 0.9f, 0.0, false);
    const auto button = D2D1::RectF(width - 8.0f - buttonW, 8.0f, width - 8.0f, height - 8.0f);
    p.Round(button, 9.0f, p.Brush(Rgb(0xFFFFFF, 1.0f)).Get());
    p.DrawLine(label, button.left + 16.0f, button.right, 15.0f, 0x111114, 1.0f, 0.0, false);
    image.moving = false;
    image.pad = 0;
    const float edges[]{button.left, button.top, button.right, button.bottom};
    for (int i = 0; i < 4; ++i) image.button[i] = static_cast<int>(std::lround(edges[i] * scale));
    return Copy(image);
}

// Finishes the drawing and hands its pixels over.
bool SpotifyCard::Copy(CardImage& image) {
    auto& p = *parts_;
    if (FAILED(p.target->EndDraw())) { p.target.Reset(); return false; }
    WICRect all{0, 0, p.width, p.height};
    ComPtr<IWICBitmapLock> lock;
    UINT stride = 0, bytes = 0;
    BYTE* data = nullptr;
    if (FAILED(p.surface->Lock(&all, WICBitmapLockRead, &lock)) || FAILED(lock->GetStride(&stride)) ||
        FAILED(lock->GetDataPointer(&bytes, &data))) return false;
    image.width = p.width; image.height = p.height;
    const auto row = static_cast<std::size_t>(p.width) * 4;
    image.bgra.resize(row * static_cast<std::size_t>(p.height));
    for (int y = 0; y < p.height; ++y)
        std::memcpy(image.bgra.data() + row * static_cast<std::size_t>(y), data + static_cast<std::size_t>(stride) * y, row);
    return true;
}

}  // namespace rs::app
