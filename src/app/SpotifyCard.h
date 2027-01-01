// Draws the "now playing" card into memory. The overlay window and the preview
// on the settings page both use it, so they always look the same.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/SpotifyOverlaySettings.h"
#include "backend/NowPlaying.h"

namespace rs::app {

struct CardImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> bgra;  // premultiplied alpha
    bool moving = false;             // needs new frames to stay smooth
    int pad = 0;                     // space around the card for the resize handles
    int button[4]{};                 // left, top, right, bottom of a button to click
};

class SpotifyCard {
public:
    explicit SpotifyCard(const std::filesystem::path& fonts);
    ~SpotifyCard();

    // `seconds` drives the animations, `handles` above 0 draws
    // the frame for moving and resizing, in pixels per unit.
    // False when Windows could not draw it.
    bool Draw(const backend::NowPlaying& song, const SpotifyOverlaySettings& settings, float scale,
              double seconds, CardImage& image, float handles = 0.0f);

    // The hint and the Done button shown while the card is being moved.
    bool DrawHint(const std::wstring& hint, const std::wstring& done, float scale, CardImage& image);

private:
    bool Copy(CardImage& image);

    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace rs::app
