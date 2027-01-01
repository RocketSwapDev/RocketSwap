// Spotify overlay: stored settings, song times, cover colors and card drawing.
#include <windows.h>
#include <objbase.h>

#include <chrono>
#include <cstdio>
#include <iterator>

#include "app/SpotifyCard.h"
#include "app/SpotifyOverlaySettings.h"
#include "backend/NowPlaying.h"

using namespace rs;
using Settings = app::SpotifyOverlaySettings;

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (false)

static std::vector<std::uint8_t> Solid(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    std::vector<std::uint8_t> pixels;
    for (int i = 0; i < 64 * 64; ++i) pixels.insert(pixels.end(), {b, g, r, 255});
    return pixels;
}

static void StoredSettings() {
    Settings s;
    s.enabled = s.anyPlayer = s.onlyOnChange = true;
    s.hideWhenPaused = s.showCover = s.showArtist = s.showProgress = s.showBars = false;
    s.style = Settings::Compact; s.color = Settings::White; s.backdrop = Settings::CustomBackdrop;
    s.customText = true; s.customColor = 0x123456; s.customBackdrop = 0xFFFFFF; s.customTextColor = 0;
    s.key = 9; s.size = 1.25f; s.background = 0.5f; s.x = 0.25f; s.y = 0.75f;
    CHECK(app::ReadSpotifyOverlay(app::WriteSpotifyOverlay(s)) == s);
    CHECK(app::ReadSpotifyOverlay("") == Settings{});
    CHECK(app::ReadSpotifyOverlay("{\"style\": 1, \"size\":") == Settings{});
    CHECK(app::ReadSpotifyOverlay("[1, 2]") == Settings{});
    const auto odd = app::ReadSpotifyOverlay(
        R"({"enabled":"yes","style":99,"color":-1,"backdrop":2.5,"customColor":16777216,"key":"F9","size":50,"background":-3,"x":7,"y":null})");
    CHECK(!odd.enabled && odd.style == Settings::Card && odd.color == Settings::CoverColor);
    CHECK(odd.backdrop == Settings::Dark && odd.key == 0 && odd.customColor == Settings{}.customColor);
    CHECK(odd.size == app::kLargestOverlay && odd.background == 0.0f && odd.x == 1.0f && odd.y == Settings{}.y);
    // Dragging: stays on the screen and catches on the edges, the margin and the middle.
    CHECK(app::SnapOverlay(-3.0f, 1000.0f, 28.0f) == 0.0f && app::SnapOverlay(9.0f, 1000.0f, 28.0f) == 1.0f);
    CHECK(app::SnapOverlay(0.503f, 1000.0f, 28.0f) == 0.5f && app::SnapOverlay(0.03f, 1000.0f, 28.0f) == 0.028f);
    CHECK(app::SnapOverlay(0.3f, 1000.0f, 28.0f) == 0.3f && app::SnapOverlay(0.2f, 0.0f, 28.0f) >= 0.0f);
    // Resizing follows the dragged corner and stops at the smallest and largest size.
    CHECK(std::abs(app::ResizeOverlay(510.0f, 126.0f, 340.0f, 84.0f) - 1.5f) < 0.001f);
    CHECK(app::ResizeOverlay(-900.0f, -900.0f, 340.0f, 84.0f) == app::kSmallestOverlay);
    CHECK(app::ResizeOverlay(9000.0f, 84.0f, 340.0f, 84.0f) == app::kLargestOverlay);
    CHECK(app::SpotifyOverlayVirtualKey(0) == 0);
    CHECK(app::SpotifyOverlayVirtualKey(1) == VK_F1 && app::SpotifyOverlayVirtualKey(8) == VK_F8);
    CHECK(app::SpotifyOverlayVirtualKey(9) == VK_F10 && app::SpotifyOverlayVirtualKey(10) == VK_F11);
    CHECK(app::SpotifyOverlayVirtualKey(11) == 0);
}

static void Songs() {
    CHECK(backend::IsSpotifySource(L"Spotify.exe"));
    CHECK(backend::IsSpotifySource(L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify"));
    CHECK(!backend::IsSpotifySource(L"chrome.exe") && !backend::IsSpotifySource(L""));
    CHECK(backend::SongTime(0) == L"0:00" && backend::SongTime(65.9) == L"1:05");
    CHECK(backend::SongTime(3725) == L"1:02:05" && backend::SongTime(-4) == L"0:00");
    backend::NowPlaying song;
    const auto now = backend::NowPlaying::Clock::now();
    song.position = 10.0; song.duration = 100.0; song.sampledAt = now;
    CHECK(song.PositionAt(now + std::chrono::seconds(5)) == 10.0);
    song.playing = true;
    CHECK(song.PositionAt(now + std::chrono::seconds(5)) == 15.0);
    CHECK(song.PositionAt(now - std::chrono::seconds(5)) == 10.0);
    CHECK(song.PositionAt(now + std::chrono::seconds(500)) == 100.0);
}

static void Colors() {
    const auto red = backend::HighlightColor(Solid(120, 10, 10));
    CHECK((red >> 16) > 200 && (red >> 16) > (red >> 8 & 255) + 40);
    const auto blue = backend::HighlightColor(Solid(5, 5, 90));
    CHECK((blue & 255) > 200 && (blue >> 16) > 60);  // lifted so it reads on a dark card
    CHECK(backend::HighlightColor(Solid(0, 0, 0)) == 0xE6E6EA);
    CHECK(backend::HighlightColor(Solid(200, 200, 200)) == 0xE6E6EA);
    CHECK(backend::HighlightColor({}) == 0xE6E6EA);
}

static void Drawing(const std::filesystem::path& fonts) {
    app::SpotifyCard card(fonts);
    app::CardImage image;
    backend::NowPlaying song;
    song.active = song.playing = true;
    song.duration = 200.0; song.position = 50.0;
    song.sampledAt = backend::NowPlaying::Clock::now();
    song.changedAt = song.sampledAt - std::chrono::seconds(1);
    auto cover = std::make_shared<backend::CoverArt>();
    cover->width = cover->height = 64; cover->bgra = Solid(200, 40, 40); cover->color = 0xFF4040;
    for (const wchar_t* title : {L"Song", L"A very long song title that can never fit on the card (Extended Remix)",
                                 L"\u591C\u306B\u99C6\u3051\u308B", L""})
        for (int style = 0; style < Settings::StyleCount; ++style)
            for (int parts = 0; parts < 16; ++parts)
                for (const float scale : {0.6f, 1.0f, 2.75f}) {
                    Settings s;
                    s.style = style;
                    s.showCover = parts & 1; s.showArtist = parts & 2; s.showProgress = parts & 4; s.showBars = parts & 8;
                    song.title = title; song.artist = L"Artist"; song.cover = parts & 1 ? cover : nullptr;
                    CHECK(card.Draw(song, s, scale, 3.0, image));
                    CHECK(image.bgra.size() == static_cast<std::size_t>(image.width) * image.height * 4);
                    CHECK(image.width > 60 * scale && image.width < 402 * scale);
                    bool drawn = false, valid = true;
                    for (std::size_t i = 0; i < image.bgra.size(); i += 4) {
                        const int a = image.bgra[i + 3];
                        drawn |= a != 0;
                        valid &= image.bgra[i] <= a && image.bgra[i + 1] <= a && image.bgra[i + 2] <= a;
                    }
                    CHECK(drawn && valid);
                }
    // Every color choice draws, and the outline for dragging changes the picture.
    song.cover = cover;
    for (int color = 0; color < Settings::ColorCount; ++color)
        for (int backdrop = 0; backdrop < Settings::BackdropCount; ++backdrop)
            for (const float background : {0.0f, 0.5f, 1.0f}) {
                Settings s;
                s.color = color; s.backdrop = backdrop; s.background = background; s.customText = background == 0.5f;
                CHECK(card.Draw(song, s, 1.0f, 3.0, image));
            }
    Settings solid;
    solid.backdrop = Settings::Light; solid.background = 1.0f;
    CHECK(card.Draw(song, solid, 1.0f, 3.0, image));
    const auto at = (static_cast<std::size_t>(5) * image.width + image.width / 2) * 4;
    CHECK(image.bgra[at] > 230 && image.bgra[at + 1] > 230 && image.bgra[at + 2] > 230 && image.bgra[at + 3] == 255);
    const auto plainCard = image.bgra;
    const int plainW = image.width, plainH = image.height;
    CHECK(image.pad == 0);
    // The frame adds room for its handles and leaves the card its size.
    CHECK(card.Draw(song, solid, 1.0f, 3.0, image, 1.0f) && image.bgra != plainCard && image.pad > 0);
    CHECK(image.width - image.pad * 2 == plainW && image.height - image.pad * 2 == plainH);
    // Even text without a background can be grabbed everywhere.
    Settings bare;
    bare.style = Settings::TextOnly;
    CHECK(card.Draw(song, bare, 1.0f, 3.0, image, 1.0f));
    bool solidArea = true;
    for (int y = image.pad + 6; y < image.height - image.pad - 6; ++y)
        for (int x = image.pad + 6; x < image.width - image.pad - 6; ++x)
            solidArea &= image.bgra[(static_cast<std::size_t>(y) * image.width + x) * 4 + 3] != 0;
    CHECK(solidArea);
    CHECK(card.DrawHint(L"Drag the card", L"Done", 1.5f, image));
    CHECK(image.button[0] > 0 && image.button[2] > image.button[0] && image.button[2] < image.width && image.button[3] < image.height);
    // Only a long title or the sound bars need constant redraws.
    Settings still;
    still.showBars = false;
    song.title = L"Song";
    CHECK(card.Draw(song, still, 1.0f, 3.0, image) && !image.moving);
    song.title = L"A very long song title that can never fit on the card (Extended Remix)";
    CHECK(card.Draw(song, still, 1.0f, 3.0, image) && image.moving);
    // A missing font folder falls back to the Windows font.
    app::SpotifyCard plain(fonts / L"missing");
    CHECK(plain.Draw(song, Settings{}, 1.0f, 3.0, image));
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) { std::printf("Usage: RocketSwapSpotifyOverlayContracts <assets/fonts folder>\n"); return 2; }
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    StoredSettings();
    Songs();
    Colors();
    Drawing(argv[1]);
    CoUninitialize();
    std::printf(failures ? "%d checks failed\n" : "Spotify overlay checks passed\n", failures);
    return failures ? 1 : 0;
}
