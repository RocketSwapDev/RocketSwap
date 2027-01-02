#pragma once

namespace rs::ui {

// Shown before launching with UE3 Style while the graphics aren't maxed out.
enum class GraphicsPromptChoice { None, Launch, Settings };

bool GraphicsPromptNeeded();
void OpenGraphicsPrompt();
GraphicsPromptChoice DrawGraphicsPrompt(bool gameRunning);

}  // namespace rs::ui
