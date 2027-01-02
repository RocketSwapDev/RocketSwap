#pragma once
#include <imgui_internal.h>

#include "ui/pages/Page.h"

namespace rs::ui {

// The banner on top of the Unreal Engine page. The Unreal Engine 6 logo bends
// into the Unreal Engine 3 one and back, over and over, and the title changes
// with it.
class EngineBanner {
public:
    void Restart() { time_ = 0.0f; }
    void Draw(const ImRect& bounds, const char* intro, PageContext& context);
private:
    float time_ = 0.0f;
};

}  // namespace rs::ui
