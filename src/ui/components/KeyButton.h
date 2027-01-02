#pragma once
#include <imgui_internal.h>

#include <string>

namespace rs::ui {

// Shows a key of the keyboard. Click it and press another key to change it; Esc
// keeps the old one. Mouse buttons, media keys, Ctrl, Shift, Alt and the Windows
// keys don't count. True when key has changed.
bool KeyButton(const char* id, const ImRect& bounds, int& key);
// Wide enough for the key and for what it says while it waits for another one.
float KeyButtonWidth(int key);
float KeyButtonHeight();

}  // namespace rs::ui
