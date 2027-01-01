#pragma once
#include <filesystem>
#include <string>
#include <utility>

namespace rs::backend {
// UE6 Style: taller arena grass and film colors inside the stock game files.
// Applied last at launch and restored first after the game closes.
struct EngineStyleSettings {
    bool enabled = false;
    bool grass = true;
    bool colors = true;
    int height = 20;          // the game's own grass is 8 units tall
    bool askGraphics = true;  // offer to max out the graphics before launching
};
EngineStyleSettings LoadEngineStyle();
bool SaveEngineStyle(const EngineStyleSettings& settings, std::string& error);
std::pair<bool, std::string> PrepareEngineStyle(const std::filesystem::path& game, const std::filesystem::path& assets);
std::pair<bool, std::string> RestoreEngineStyle(const std::filesystem::path& assets);
}
