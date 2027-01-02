#pragma once
#include <future>

#include "backend/EngineStyle.h"
#include "ui/components/EngineBanner.h"
#include "ui/pages/Page.h"

namespace rs::ui {
class UnrealEnginePage final : public IPage {
public:
    enum Tab { EngineTab, StyleTab, RaysTab, UpscalingTab, GraphicsTab, DetailsTab, TabCount };
    void Draw(const ImRect& content, PageContext& context) override;
private:
    void DrawEngines(ImRect& area, PageContext& context);
    void DrawEpic(ImRect& area, PageContext& context);
    void DrawStyle(ImRect& area);
    void DrawRays(ImRect& area);
    void DrawUpscaling(ImRect& area);
    void DrawGraphics(ImRect& area, PageContext& context);
    void DrawDetails(ImRect& area);
    void PickFirst(ImRect& area, const char* title, const char* detail);
    void Select(int engine, PageContext& context);
    bool Save(const backend::EngineStyleSettings& before);

    EngineBanner banner_;
    backend::EngineStyleSettings settings_;
    int tab_ = EngineTab;
    int lastFrame_ = -10;
    double epicCheck_ = 0.0;  // when to look at Epic's launch options again
    bool epicOff_ = false, gameRuns_ = false;
    std::future<bool> rayCheck_;
    bool raysWork_ = true;    // until the check says otherwise
};
}  // namespace rs::ui
