#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

#include "backend/EngineGraphics.h"

namespace rs::backend {
// UE3 Style: taller arena grass, plainer pitches and film colors inside the stock game files.
// Applied last at launch and restored first after the game closes.
struct EngineStyleSettings {
    bool enabled = false;
    bool grass = true;
    bool colors = true;
    int height = 15;          // the game's own grass is 8 units tall
    bool askGraphics = true;  // offer to max out the graphics before launching
    // UE3 Ray Marched and UE3 Ray Tracing: UE3 Style plus RocketSwap's own lighting, without the anti-cheat.
    bool offline = false;
    int offlineQuality = 1;      // 0 Balanced, 1 High, 2 Ultra
    bool rays = false;           // ray tracing, for strong graphics cards only
    int rayQuality = 0;          // 0 High, 1 Max
    int upscale = 0;             // 0 off, 1 Native, 2 Ultra Quality, 3 Quality, 4 Balanced, 5 Performance
    int upscaler = 0;            // 0 FSR 3, 1 RocketSwap's own
    bool epicAuto = true;        // RocketSwap switches the anti-cheat off and on in Epic (EpicAntiCheat.h)
    int compareKey = 0x79;       // F10: the new light off and on in the game, with Ctrl it saves a capture
    bool Offline() const { return enabled && offline; }
    bool RayTracing() const { return Offline() && rays; }
    const char* Name() const { return RayTracing() ? "UE3 Ray Tracing" : Offline() ? "UE3 Ray Marched" : enabled ? "UE3 Style" : "Unreal Engine 3"; }
};
EngineStyleSettings LoadEngineStyle();
bool SaveEngineStyle(const EngineStyleSettings& settings, std::string& error);
// progress gets the finished part, from 0 to 1, while the arenas are prepared.
std::pair<bool, std::string> PrepareEngineStyle(const std::filesystem::path& game, const std::filesystem::path& assets,
                                                const std::function<void(float)>& progress = {});
std::pair<bool, std::string> RestoreEngineStyle(const std::filesystem::path& assets);
// Rocket League's own TASystemSettings.ini.
std::filesystem::path GraphicsSettingsFile();
// Puts the chosen engine's graphics settings in place once the game is closed.
// Throws a message for the player when it cannot.
graphics::EngineSwitch SyncEngineGraphics(bool gameRunning);
// Upscaling: the game draws smaller for its next start (Native: in full size), and the player's own render scale comes back after it.
inline constexpr int kUpscalePercent[] = {100, 100, 77, 67, 58, 50};
bool LowerRenderScale(int upscale, std::string& error);
void RestoreRenderScale();
}
