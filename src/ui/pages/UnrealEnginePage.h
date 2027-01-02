#pragma once
#include "backend/EngineStyle.h"
#include "ui/pages/Page.h"

namespace rs::ui {
class UnrealEnginePage final : public IPage {
public:
    void Draw(const ImRect& content, PageContext& context) override;
private:
    backend::EngineStyleSettings settings_;
    int lastFrame_ = -10;
    double epicCheck_ = 0.0;  // when to look at Epic's launch options again
    bool epicOff_ = false, gameRuns_ = false;
};
}  // namespace rs::ui
