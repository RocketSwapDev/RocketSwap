#pragma once
#include <filesystem>
#include <string>

#include "backend/EngineStyle.h"
#include "backend/OfflineSession.h"

namespace rs::backend {
// Gets UE3 Ray Marched or UE3 Ray Tracing ready for the next start of the game and watches it in the background.
// error says what the player can do when it is not possible.
bool ArmOfflineGraphics(const std::filesystem::path& game, const EngineStyleSettings& settings, std::string& error);
// Takes the layer out again. False when it is still in the way of a normal start.
bool RemoveOfflineGraphics(const std::filesystem::path& game);
// Ends the session when RocketSwap closes.
void StopOfflineGraphics();
offline::State OfflineGraphicsState();
// Tells a game that is already running about a new compare key. The next start reads it from the settings.
void ChangeCompareKey(int key);
// Whether a graphics card in this PC can trace rays. Takes a moment, so ask in the background.
bool RayTracingSupported();
}
