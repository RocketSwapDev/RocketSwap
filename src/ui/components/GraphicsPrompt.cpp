#include "ui/components/GraphicsPrompt.h"

#include <algorithm>
#include <string>

#include "backend/EngineStyle.h"
#include "ui/components/Button.h"
#include "ui/components/Checkbox.h"
#include "ui/components/GraphicsPanel.h"
#include "ui/components/Modal.h"
#include "ui/components/Toast.h"
#include "ui/core/Draw.h"
#include "ui/core/Layout.h"
#include "ui/theme/Theme.h"
#include "ui/theme/Typography.h"

namespace rs::ui {
namespace {
constexpr char kPrompt[] = "##engineStyleGraphics";
bool dontAskAgain = false;

void RememberChoice() {
    if (!dontAskAgain) return;
    auto settings = backend::LoadEngineStyle();
    settings.askGraphics = false;
    std::string error;
    if (!backend::SaveEngineStyle(settings, error)) PushToast(ToastTone::Warning, "Unreal Engine", error);
}
}  // namespace

bool GraphicsPromptNeeded() {
    const auto settings = backend::LoadEngineStyle();
    return settings.enabled && settings.askGraphics && CurrentGraphicsLevel() == GraphicsLevel::Lower;
}

void OpenGraphicsPrompt() {
    dontAskAgain = false;
    OpenModal(kPrompt);
}

GraphicsPromptChoice DrawGraphicsPrompt(bool gameRunning) {
    if (!ImGui::IsPopupOpen(kPrompt)) return GraphicsPromptChoice::None;
    const auto& c = theme::C();
    const auto& m = theme::M();
    const float scale = theme::Active().scale();
    const float width = std::min(600.0f * scale, ImGui::GetMainViewport()->Size.x - 40.0f * scale);
    const float innerWidth = width - m.xxl * 2.0f;
    const char* message = "The Unreal Engine 6 inspired looks are at their best with every graphics setting at its highest. "
                          "The tall grass only shows when Detail mode is High.";
    const char* note = "This can lower your FPS. Your normal settings are saved and come back when you switch to Unreal Engine 3.";
    const float messageHeight = draw::TextWrappedHeight(type::Role::ReadingBody, innerWidth, message);
    const float noteHeight = draw::TextWrappedHeight(type::Role::Body, innerWidth, note);
    const float checkHeight = std::max(CheckboxSize(), type::LineHeight(type::Role::Body));
    ModalOptions options;
    options.title = "Max out your graphics first?";
    options.icon = icons::Icon::Sparkle;
    options.width = width;
    const ModalFrame frame = BeginModal(kPrompt, options, messageHeight + m.lg + noteHeight + m.xl + checkHeight,
                                        ButtonHeight(ButtonSize::Large));
    if (!frame.open) return GraphicsPromptChoice::None;
    auto choice = GraphicsPromptChoice::None;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImRect body = frame.body;
    draw::TextWrapped(dl, type::Role::ReadingBody, TakeTop(body, messageHeight).Min, innerWidth, c.textPrimary, message);
    SkipTop(body, m.lg);
    draw::TextWrapped(dl, type::Role::Body, TakeTop(body, noteHeight).Min, innerWidth, c.textSecondary, note);
    SkipTop(body, m.xl);
    CheckboxWithLabel("##graphicsPromptSkip", TakeTop(body, checkHeight), "Don't ask again", dontAskAgain);

    ImRect footer = frame.footer;
    const float part = (footer.GetWidth() - m.md * 2.0f) / 3.0f;
    ButtonOptions max;
    max.variant = ButtonVariant::Primary;
    max.size = ButtonSize::Large;
    if (Button("##graphicsPromptMax", TakeLeft(footer, part), "Max out and launch", max)) {
        std::string error;
        if (MaxOutGraphics(gameRunning, error)) {
            RememberChoice();
            choice = GraphicsPromptChoice::Launch;
            CloseModal();
        } else {
            PushToast(ToastTone::Error, "Could not apply graphics", error);
        }
    }
    footer.Min.x += m.md;
    ButtonOptions plain;
    plain.size = ButtonSize::Large;
    if (Button("##graphicsPromptLaunch", TakeLeft(footer, part), "Launch anyway", plain)) {
        RememberChoice();
        choice = GraphicsPromptChoice::Launch;
        CloseModal();
    }
    footer.Min.x += m.md;
    if (Button("##graphicsPromptSettings", footer, "Change settings", plain)) {
        choice = GraphicsPromptChoice::Settings;
        CloseModal();
    }
    EndModal(frame);
    return choice;
}

}  // namespace rs::ui
