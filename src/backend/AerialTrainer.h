#pragma once
#include <filesystem>
#include <string>
#include <utility>
namespace rs::backend {
// Freeplay aerial trainer: a reversible TAGame.upk script edit applied for
// one game session by the native helper (no injection, no BakkesMod).
struct AerialTrainerSettings {
    bool enabled = false;
    std::string difficulty = "hard";  // easy, medium or hard
    std::string ghostBody = "octane"; // octane, fennec or dominus
    bool hitboxes = true;             // hitbox outlines on the ghost and the car
};
AerialTrainerSettings LoadAerialTrainer();
bool SaveAerialTrainer(const AerialTrainerSettings&, std::string& error);
std::pair<bool, std::string> PrepareAerialTrainer(const std::filesystem::path& game, const std::filesystem::path& assets);
std::pair<bool, std::string> RestoreAerialTrainer(const std::filesystem::path& assets);
}
