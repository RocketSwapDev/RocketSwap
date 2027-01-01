// Look and behavior of the Spotify overlay, and how it is stored.
#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include <nlohmann/json.hpp>

namespace rs::app {

inline constexpr float kSmallestOverlay = 0.6f, kLargestOverlay = 2.5f;

struct SpotifyOverlaySettings {
    enum Style { Card, Compact, TextOnly, StyleCount };
    enum Color { CoverColor, SpotifyGreen, White, CustomColor, ColorCount };
    enum Backdrop { Dark, CoverBackdrop, Light, CustomBackdrop, BackdropCount };

    bool enabled = false;
    bool anyPlayer = false;     // false: only Spotify
    bool onlyOnChange = false;  // show for a few seconds when a song starts
    bool hideWhenPaused = true;
    bool showCover = true;
    bool showArtist = true;
    bool showProgress = true;
    bool showBars = true;
    int style = Card;
    int color = CoverColor;
    int backdrop = Dark;
    bool customText = false;    // false: picks light or dark text to suit the background
    unsigned customColor = 0x8B5CF6;      // 0xRRGGBB
    unsigned customBackdrop = 0x1B1F3B;
    unsigned customTextColor = 0xFFFFFF;
    int key = 0;                // index into kSpotifyOverlayKeys
    float size = 1.0f;
    float background = 0.85f;   // opacity
    float x = 0.018f;           // place on the screen: 0 is the left or top edge, 1 the right or bottom
    float y = 0.972f;

    bool operator==(const SpotifyOverlaySettings&) const = default;
};

// F9 belongs to the Workshop menu. F1 is 0x70.
inline constexpr const char* kSpotifyOverlayKeys[] = {"None", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F10", "F11"};
inline int SpotifyOverlayVirtualKey(int index) {
    if (index <= 0 || index >= static_cast<int>(std::size(kSpotifyOverlayKeys))) return 0;
    return 0x6F + std::stoi(kSpotifyOverlayKeys[index] + 1);
}

inline std::string WriteSpotifyOverlay(const SpotifyOverlaySettings& s) {
    return nlohmann::json{{"version", 1}, {"enabled", s.enabled}, {"anyPlayer", s.anyPlayer},
                          {"onlyOnChange", s.onlyOnChange}, {"hideWhenPaused", s.hideWhenPaused},
                          {"showCover", s.showCover}, {"showArtist", s.showArtist},
                          {"showProgress", s.showProgress}, {"showBars", s.showBars},
                          {"style", s.style}, {"color", s.color}, {"backdrop", s.backdrop},
                          {"customText", s.customText}, {"customColor", s.customColor},
                          {"customBackdrop", s.customBackdrop}, {"customTextColor", s.customTextColor},
                          {"x", s.x}, {"y", s.y}, {"key", kSpotifyOverlayKeys[s.key]}, {"size", s.size},
                          {"background", s.background}}.dump(2);
}

// Anything missing or damaged keeps its default.
inline SpotifyOverlaySettings ReadSpotifyOverlay(const std::string& text) {
    SpotifyOverlaySettings s;
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (!json.is_object()) return s;
    const auto flag = [&](const char* name, bool& value) {
        if (const auto it = json.find(name); it != json.end() && it->is_boolean()) value = it->get<bool>();
    };
    const auto choice = [&](const char* name, int& value, int count) {
        if (const auto it = json.find(name); it != json.end() && it->is_number_integer()) {
            const auto read = it->get<long long>();
            if (read >= 0 && read < count) value = static_cast<int>(read);
        }
    };
    const auto number = [&](const char* name, float& value, float low, float high) {
        if (const auto it = json.find(name); it != json.end() && it->is_number())
            value = std::clamp(it->get<float>(), low, high);
    };
    flag("enabled", s.enabled);
    flag("anyPlayer", s.anyPlayer);
    flag("onlyOnChange", s.onlyOnChange);
    flag("hideWhenPaused", s.hideWhenPaused);
    flag("showCover", s.showCover);
    flag("showArtist", s.showArtist);
    flag("showProgress", s.showProgress);
    flag("showBars", s.showBars);
    choice("style", s.style, SpotifyOverlaySettings::StyleCount);
    choice("color", s.color, SpotifyOverlaySettings::ColorCount);
    choice("backdrop", s.backdrop, SpotifyOverlaySettings::BackdropCount);
    flag("customText", s.customText);
    const auto rgb = [&](const char* name, unsigned& value) {
        int read = static_cast<int>(value);
        choice(name, read, 0x1000000);
        value = static_cast<unsigned>(read);
    };
    rgb("customColor", s.customColor);
    rgb("customBackdrop", s.customBackdrop);
    rgb("customTextColor", s.customTextColor);
    number("size", s.size, kSmallestOverlay, kLargestOverlay);
    number("background", s.background, 0.0f, 1.0f);
    number("x", s.x, 0.0f, 1.0f);
    number("y", s.y, 0.0f, 1.0f);
    if (const auto it = json.find("key"); it != json.end() && it->is_string()) {
        const auto name = it->get<std::string>();
        const auto found = std::find(std::begin(kSpotifyOverlayKeys), std::end(kSpotifyOverlayKeys), name);
        if (found != std::end(kSpotifyOverlayKeys)) s.key = static_cast<int>(found - std::begin(kSpotifyOverlayKeys));
    }
    return s;
}

// Keeps a dragged card on the screen and lets it catch on the edge, the usual
// `margin` and the middle. `room` is how far the card can travel, in pixels.
inline float SnapOverlay(float place, float room, float margin) {
    const float edge = std::min(margin / std::max(room, 1.0f), 0.5f);
    for (const float stop : {0.0f, edge, 0.5f, 1.0f - edge, 1.0f})
        if (std::abs(place - stop) * room < 8.0f) return stop;
    return std::clamp(place, 0.0f, 1.0f);
}

// Size of the card after one corner was dragged to `dx`, `dy` from the opposite
// one, which stays put. `width` and `height` are the card at size 1.
inline float ResizeOverlay(float dx, float dy, float width, float height) {
    const float size = (dx * width + dy * height) / std::max(1.0f, width * width + height * height);
    return std::clamp(size, kSmallestOverlay, kLargestOverlay);
}

}  // namespace rs::app
