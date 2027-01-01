#pragma once
#include <filesystem>
#include <string>
#include <utility>
namespace rs::backend {
// Unlimited flips in offline Freeplay: a reversible TAGame.upk script edit
// applied for one game session by the native helper. The toggle key and button
// are read by the game script itself, so they work while you play.
struct UnlimitedFlipsSettings {
    bool enabled = false;
    std::string key = "F3";        // a key from kUnlimitedFlipsKeys
    std::string button = "none";   // an id from kUnlimitedFlipsButtons
    bool showText = true;          // "Unlimited Flips ON" in the corner of the game
};
// The same choices as KEYS and BUTTONS in tools/native-cosmetics/unlimited_flips.py.
inline constexpr const char* kUnlimitedFlipsKeys[] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F10", "F11"};
inline constexpr const char* kUnlimitedFlipsButtons[] = {"none", "dpadUp", "dpadDown", "dpadLeft", "dpadRight",
                                                         "leftStick", "rightStick"};
UnlimitedFlipsSettings LoadUnlimitedFlips();
bool SaveUnlimitedFlips(const UnlimitedFlipsSettings&, std::string& error);
std::pair<bool, std::string> PrepareUnlimitedFlips(const std::filesystem::path& game, const std::filesystem::path& assets);
std::pair<bool, std::string> RestoreUnlimitedFlips(const std::filesystem::path& assets);
}
