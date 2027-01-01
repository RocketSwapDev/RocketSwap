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
};
}  // namespace rs::ui
