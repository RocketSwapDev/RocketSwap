#pragma once

#include <imgui_internal.h>
#include <string>

#include "ui/pages/Page.h"

namespace rs::ui {

// Rocket League's own graphics settings, shared by Settings > Performance and
// the Unreal Engine page. Draws from the top of `area` down.
void DrawGraphicsPanel(ImRect& area, PageContext& context, const char* advice, bool busy = false);

enum class GraphicsLevel { Unknown, Lower, Max };
// Reads the game's settings file again when it changed.
GraphicsLevel CurrentGraphicsLevel();
// Backs up the original settings and applies the best ones.
bool MaxOutGraphics(bool gameRunning, std::string& error);

}  // namespace rs::ui
