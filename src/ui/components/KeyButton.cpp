#include "ui/components/KeyButton.h"

#include <windows.h>

#include <algorithm>
#include <array>

#include "app/Localization.h"
#include "backend/QuickChat.h"
#include "ui/components/Button.h"

namespace rs::ui {
namespace {

constexpr const char* kWaiting = "Press a key";

// Only one button can wait for a key at a time.
struct Capture {
    ImGuiID id = 0;
    int frame = 0;      // when it was drawn last
    int taken = 0;      // the key that was just picked, until it is let go
    std::array<bool, 256> held{};
};
Capture g_capture;

bool Down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

bool Allowed(int key) {
    return key >= VK_BACK && key != VK_ESCAPE && key != VK_SHIFT && key != VK_CONTROL && key != VK_MENU && key != VK_LWIN && key != VK_RWIN &&
           !(key >= VK_LSHIFT && key <= VK_LAUNCH_APP2) && MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC_EX) != 0;
}

bool InFront() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

ButtonOptions Look(bool waiting) {
    ButtonOptions options;
    options.size = ButtonSize::Small;
    options.variant = waiting ? ButtonVariant::Primary : ButtonVariant::Secondary;
    return options;
}

}  // namespace

float KeyButtonWidth(int key) {
    return std::max(ButtonWidth(backend::quickchat::KeyName(key).c_str(), Look(false)), ButtonWidth(app::Tr(kWaiting), Look(true)));
}

float KeyButtonHeight() { return ButtonHeight(ButtonSize::Small); }

bool KeyButton(const char* id, const ImRect& bounds, int& key) {
    Capture& capture = g_capture;
    const ImGuiID self = ImGui::GetID(id);
    const int frame = ImGui::GetFrameCount();
    bool changed = false;
    if (capture.id == self) {
        // Leaving the page or the window ends it.
        if (frame - capture.frame > 1 || !InFront() || Down(VK_ESCAPE)) capture.id = 0;
        for (int i = 0; capture.id && i < 255; ++i) {
            const bool down = Down(i);
            if (down && !capture.held[i] && Allowed(i)) {
                changed = key != i;
                key = capture.taken = i;
                capture.id = 0;
            }
            capture.held[i] = down;
        }
        capture.frame = frame;
    }
    const bool waiting = capture.id == self;
    const bool pressed = Button(id, bounds, waiting ? kWaiting : backend::quickchat::KeyName(key).c_str(), Look(waiting));
    // Space and Enter also press the button, but not while they are being picked.
    if (capture.taken) {
        if (!Down(capture.taken)) capture.taken = 0;
    } else if (pressed) {
        capture.id = waiting ? 0 : self;
        capture.frame = frame;
        for (int i = 0; i < 255; ++i) capture.held[i] = Down(i);
    }
    return changed;
}

}  // namespace rs::ui
