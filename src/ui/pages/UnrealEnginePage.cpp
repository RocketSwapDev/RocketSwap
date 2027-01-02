#include "ui/pages/UnrealEnginePage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

#include "backend/EpicAntiCheat.h"
#include "backend/OfflineGraphics.h"
#include "ui/components/Button.h"
#include "ui/components/Dropdown.h"
#include "ui/components/GraphicsPanel.h"
#include "ui/components/PageHeader.h"
#include "ui/components/Panel.h"
#include "ui/components/StatusBadge.h"
#include "ui/components/Toast.h"
#include "ui/components/Toggle.h"
#include "ui/core/Draw.h"
#include "ui/core/Layout.h"
#include "ui/core/ScrollArea.h"
#include "ui/core/Widget.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Theme.h"
#include "ui/theme/Typography.h"

namespace rs::ui {
namespace {

struct Engine { const char* name; const char* badge; BadgeTone tone; const char* detail; };
constexpr Engine kEngines[] = {
    {"Unreal Engine 3", "Default", BadgeTone::Neutral, "The normal Rocket League look. Nothing changes in your game."},
    {"UE6 Style", "Experimental", BadgeTone::Warning, "Tall 3D grass, film colors and deeper shadows, inspired by Unreal Engine 6."},
    {"UE6 Offline", "No online", BadgeTone::Warning, "UE6 Style plus ray marched lighting, shadows, reflections and light beams. Runs without the anti-cheat, "
                                 "so only for free play, training, bots, LAN and replays."},
    {"UE6 Ray Tracing", "Extremely demanding", BadgeTone::Error, "UE6 Offline with real ray tracing for light, shadows and reflections. Can cut your FPS "
                                                                  "in half or worse, so it's only for strong graphics cards."},
};
constexpr Engine kNoRays{"UE6 Ray Tracing", "Not supported", BadgeTone::Neutral, "Your graphics card or its driver can't do this kind of ray tracing. "
                                                                                 "A driver update can help on newer cards."};

float EngineCardHeight(float width, const Engine& engine) {
    const auto& m = theme::M();
    return m.xl * 2.0f + std::max(type::LineHeight(type::Role::SectionTitle), BadgeHeight()) + m.sm +
           draw::TextWrappedHeight(type::Role::Body, width - m.xl * 2.0f, engine.detail);
}

bool EngineCard(const char* id, const ImRect& bounds, const Engine& engine, bool selected, bool disabled) {
    const auto& c = theme::C();
    const auto& m = theme::M();
    const Interaction state = Interactive(id, Snap(bounds), disabled);
    if (!state.visible) return false;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    draw::Rect(dl, state.bounds, selected ? c.accentSubtle : theme::Mix(c.surface, c.surfaceHover, state.hover), m.radiusLg);
    draw::RectOutline(dl, state.bounds, selected ? c.accent : theme::Mix(c.border, c.borderStrong, state.hover), m.radiusLg,
                      selected ? m.borderWidth * 1.6f : m.borderWidth);
    draw::FocusRing(dl, state.bounds, m.radiusLg, state.focus);
    ImRect inner = Inset(state.bounds, m.xl);
    ImRect title = TakeTop(inner, std::max(type::LineHeight(type::Role::SectionTitle), BadgeHeight()));
    draw::TextIn(dl, type::Role::SectionTitle, title, disabled ? c.textTertiary : c.textPrimary, engine.name, draw::Align::Left);
    BadgeOptions badge;
    badge.tone = engine.tone;
    StatusBadge(ImVec2(title.Min.x + draw::TextSize(type::Role::SectionTitle, engine.name).x + m.lg,
                       title.GetCenter().y - BadgeHeight(badge) * 0.5f),
                engine.badge, badge);
    SkipTop(inner, m.sm);
    draw::TextWrapped(dl, type::Role::Body, inner.Min, inner.GetWidth(), disabled ? c.textTertiary : c.textSecondary, engine.detail);
    return state.pressed;
}

}  // namespace

void UnrealEnginePage::Draw(const ImRect& content, PageContext& context) {
    const auto& m = theme::M();
    const float scale = theme::Active().scale();
    // Read the saved choice when the page opens; the launch prompt can change it too.
    const int frame = ImGui::GetFrameCount();
    if (frame - lastFrame_ > 1) settings_ = backend::LoadEngineStyle();
    if (lastFrame_ < 0) rayCheck_ = std::async(std::launch::async, backend::RayTracingSupported);
    if (rayCheck_.valid() && rayCheck_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) raysWork_ = rayCheck_.get();
    lastFrame_ = frame;

    ImGui::SetCursorScreenPos(content.Min);
    if (!BeginScrollArea("##unrealEngineScroll", content.GetSize())) {
        EndScrollArea();
        return;
    }
    ImRect area = PageColumn(content.GetWidth(), 1040.0f * scale);
    const float width = area.GetWidth();
    const char* intro = "Choose how Rocket League looks. Your choice applies the next time you launch.";
    PageHeader(TakeTop(area, PageHeaderHeight(intro, width)), "Unreal Engine", intro);
    SkipTop(area, m.xl);

    const auto save = [&](const backend::EngineStyleSettings& before) {
        std::string error;
        if (backend::SaveEngineStyle(settings_, error)) return true;
        settings_ = before;
        PushToast(ToastTone::Error, "Unreal Engine", error);
        return false;
    };

    // --- engine ---------------------------------------------------------
    {
        constexpr int count = static_cast<int>(std::size(kEngines));
        const int columns = width >= 700.0f * scale ? 2 : 1;
        const float gap = m.md;
        const float cardWidth = (width - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
        float cardHeight = 0.0f;
        const auto shown = [&](int i) -> const Engine& { return i == 3 && !raysWork_ ? kNoRays : kEngines[i]; };
        for (int i = 0; i < count; ++i) cardHeight = std::max(cardHeight, EngineCardHeight(cardWidth, shown(i)));
        cardHeight = std::ceil(cardHeight);
        const int rows = count / columns;
        const int current = settings_.RayTracing() ? 3 : settings_.Offline() ? 2 : settings_.enabled ? 1 : 0;
        const ImRect grid = TakeTop(area, cardHeight * static_cast<float>(rows) + gap * static_cast<float>(rows - 1));
        for (int i = 0; i < count; ++i) {
            const float x = grid.Min.x + static_cast<float>(i % columns) * (cardWidth + gap);
            const float y = grid.Min.y + static_cast<float>(i / columns) * (cardHeight + gap);
            const bool selected = current == i;
            static constexpr const char* ids[] = {"##engineUe3", "##engineUe6", "##engineOffline", "##engineRays"};
            if (EngineCard(ids[i], ImRect(x, y, x + cardWidth, y + cardHeight), shown(i), selected, i == 3 && !raysWork_) && !selected) {
                const auto before = settings_;
                settings_.enabled = i > 0;
                settings_.offline = i >= 2;
                settings_.rays = i == 3;
                if (save(before)) {
                    std::string text = i == 3 ? "Turned on for your next launch, without the anti-cheat. If it runs too slowly, pick UE6 Offline instead."
                                     : i == 2 ? "Turned on for your next launch. RocketSwap starts the game without its anti-cheat."
                                     : i ? "Turned on for your next launch. The first launch takes a bit longer."
                                         : "Your next launch uses the normal look.";
                    auto tone = ToastTone::Success;
                    context.services.game->Refresh();
                    try {
                        switch (SwitchEngineGraphics(context.services.game->Status().running)) {
                            case graphics::EngineSwitch::Kept: text += " Your normal graphics settings are saved."; break;
                            case graphics::EngineSwitch::Switched:
                                text += i ? " Your UE6 graphics settings are back." : " Your normal graphics settings are back."; break;
                            case graphics::EngineSwitch::Waiting: text += " Your graphics settings switch when you close Rocket League."; break;
                            case graphics::EngineSwitch::None: break;
                        }
                    } catch (const std::exception& e) {
                        tone = ToastTone::Warning;
                        text = std::string("Your graphics settings did not switch. ") + e.what();
                    }
                    PushToast(tone, kEngines[i].name, text);
                }
            }
        }
    }
    SkipTop(area, m.x3l);

    // --- Epic without the anti-cheat -----------------------------------
    if (ImGui::GetTime() >= epicCheck_) {
        epicCheck_ = ImGui::GetTime() + 2.0;
        epicOff_ = backend::EpicAntiCheatIsOff();
        gameRuns_ = context.services.game->Status().running;
    }
    if (epicOff_ || backend::EpicAntiCheatBusy()) {
        const bool working = backend::EpicAntiCheatBusy();
        const char* title = "Epic starts Rocket League without its anti-cheat";
        const char* detail = gameRuns_ ? "You can't play online like this. Close Rocket League first, then turn it back on here."
                                       : "You can't play online like this. Turning it back on takes -noeac out of Epic's launch options and restarts Epic.";
        ButtonOptions button;
        button.variant = ButtonVariant::Primary;
        button.size = ButtonSize::Medium;
        button.disabled = working || gameRuns_;
        const char* label = working ? "Restarting Epic..." : "Turn it back on";
        const float buttonWidth = ButtonWidth(label, button);
        const float rowHeight = std::max(ListRowHeight(detail, width - buttonWidth - m.xl * 3.0f), ButtonHeight(button.size) + m.md * 2.0f);
        ImRect card = TakeTop(area, rowHeight + m.md * 2.0f);
        Surface(card);
        card = Inset(card, 0.0f, m.md);
        if (Button("##epicAntiCheat", ListRow(card, title, detail, buttonWidth, false, ButtonHeight(button.size)), label, button)) {
            backend::TurnEpicAntiCheatOn();
            epicCheck_ = 0.0;
        }
        SkipTop(area, m.x3l);
    }

    // --- style options --------------------------------------------------
    if (settings_.enabled) {
        const char* note = "Rocket League still runs on Unreal Engine 3. This only changes how it looks on your PC, and it can lower "
                           "your FPS. A few arenas keep their normal grass or colors.";
        SectionHeading(TakeTop(area, SectionHeadingHeight("UE6 Style options", note, width) + m.md), "UE6 Style options", note);
        struct Row { const char* title; const char* detail; };
        static constexpr Row rows[] = {
            {"Tall 3D grass", "Also softens the painted squares on some pitches. Needs Detail mode on High in the graphics settings below."},
            {"Grass height", "Tall grass can hide part of low cars."},
            {"Film colors", "More contrast, deeper shadows and a softer glow."},
            {"Offer max graphics before launching", "Asks once per launch while your graphics aren't maxed out."},
        };
        static const std::vector<std::string> heights{"Short", "Medium", "Tall"};
        static constexpr int units[] = {11, 15, 20};
        const float dropdownWidth = std::min(190.0f * scale, width * 0.42f);
        float total = 0.0f;
        for (const auto& row : rows) total += ListRowHeight(row.detail, width - dropdownWidth - m.xl * 3.0f);
        ImRect panel = TakeTop(area, total + m.md * 2.0f);
        Surface(panel);
        panel = Inset(panel, 0.0f, m.md);
        const auto before = settings_;
        bool changed = false;
        for (int i = 0; i < 4; ++i) {
            const bool dropdown = i == 1;
            const bool disabled = dropdown && !settings_.grass;
            const ImRect bounds = TakeTop(panel, ListRowHeight(rows[i].detail, width - dropdownWidth - m.xl * 3.0f));
            if (i < 3) RowDivider(ImRect(bounds.Min.x, bounds.Max.y, bounds.Max.x, bounds.Max.y + 1.0f), m.xl);
            const ImRect control = ListRow(bounds, rows[i].title, rows[i].detail, dropdown ? dropdownWidth : ToggleSize().x,
                                           disabled, dropdown ? DropdownHeight() : ToggleSize().y);
            if (dropdown) {
                int selected = 0;
                for (int option = 1; option < 3; ++option)
                    if (std::abs(settings_.height - units[option]) < std::abs(settings_.height - units[selected])) selected = option;
                DropdownOptions options;
                options.disabled = disabled;
                if (Dropdown("##grassHeight", control, heights, selected, options)) {
                    settings_.height = units[selected];
                    changed = true;
                }
            } else {
                bool& value = i == 0 ? settings_.grass : i == 2 ? settings_.colors : settings_.askGraphics;
                changed |= Toggle(rows[i].title, control, value);
            }
        }
        if (changed) save(before);
        SkipTop(area, m.x3l);

        // --- UE6 Offline --------------------------------------------------
        if (settings_.Offline()) {
            const bool rays = settings_.rays;
            const char* heading = rays ? "UE6 Ray Tracing options" : "UE6 Offline options";
            const char* about = rays ? "Ray tracing is extremely demanding. Every pixel gets its own light rays, so your FPS drops a lot, most of all at 1440p and 4K. "
                                       "Press F10 in the game to compare. If something looks wrong, press Ctrl+F10 to save a capture you can send us. "
                                       "To play online, pick another engine here first."
                                     : "Press F10 in the game to compare. If something looks wrong, press Ctrl+F10 to save a capture you can send us. "
                                       "To play online, pick another engine here first.";
            SectionHeading(TakeTop(area, SectionHeadingHeight(heading, about, width) + m.md), heading, about);
            const Row offlineRows[] = {
                rays ? Row{"Ray tracing quality", "Max uses 4 times as many rays. It looks the cleanest and is the slowest."}
                     : Row{"Lighting quality", "More rays look smoother and cost more FPS."},
                {"Switch the anti-cheat in Epic for me", "RocketSwap closes and reopens Epic before you play, and again after the game so online play works. "
                                                         "If this is off, you pick \"Launch without Anti-Cheat\" in Epic yourself."},
            };
            static const std::vector<std::string> qualities{"Balanced", "High", "Ultra"}, rayQualities{"High", "Max"};
            float height = 0.0f;
            for (const auto& row : offlineRows) height += ListRowHeight(row.detail, width - dropdownWidth - m.xl * 3.0f);
            ImRect box = TakeTop(area, height + m.md * 2.0f);
            Surface(box);
            box = Inset(box, 0.0f, m.md);
            const auto old = settings_;
            const ImRect first = TakeTop(box, ListRowHeight(offlineRows[0].detail, width - dropdownWidth - m.xl * 3.0f));
            RowDivider(ImRect(first.Min.x, first.Max.y, first.Max.x, first.Max.y + 1.0f), m.xl);
            bool offlineChanged = Dropdown("##offlineQuality", ListRow(first, offlineRows[0].title, offlineRows[0].detail, dropdownWidth, false, DropdownHeight()),
                                           rays ? rayQualities : qualities, rays ? settings_.rayQuality : settings_.offlineQuality);
            const ImRect second = TakeTop(box, ListRowHeight(offlineRows[1].detail, width - dropdownWidth - m.xl * 3.0f));
            offlineChanged |= Toggle(offlineRows[1].title, ListRow(second, offlineRows[1].title, offlineRows[1].detail, ToggleSize().x, false, ToggleSize().y),
                                     settings_.epicAuto);
            if (offlineChanged) save(old);
            SkipTop(area, m.x3l);
        }

        // --- maxed or not ------------------------------------------------
        const auto level = CurrentGraphicsLevel();
        if (level != GraphicsLevel::Unknown) {
            context.services.game->Refresh();
            const bool running = context.services.game->Status().running;
            const bool maxed = level == GraphicsLevel::Max;
            const char* title = maxed ? "Your graphics are maxed out" : "Your graphics aren't maxed out";
            const char* detail = maxed ? "UE6 Style can show everything."
                                 : running ? "Close Rocket League first, then max them out here."
                                           : "Sets every option below to its highest. Your original settings are backed up first.";
            ButtonOptions button;
            button.variant = ButtonVariant::Primary;
            button.size = ButtonSize::Medium;
            button.disabled = maxed || running;
            const char* label = maxed ? "Maxed out" : "Max out graphics";
            const float buttonWidth = ButtonWidth(label, button);
            const float rowHeight = std::max(ListRowHeight(detail, width - buttonWidth - m.xl * 3.0f), ButtonHeight(button.size) + m.md * 2.0f);
            ImRect card = TakeTop(area, rowHeight + m.md * 2.0f);
            Surface(card);
            card = Inset(card, 0.0f, m.md);
            if (Button("##maxGraphics", ListRow(card, title, detail, buttonWidth, false, ButtonHeight(button.size)), label, button)) {
                std::string error;
                if (MaxOutGraphics(running, error))
                    PushToast(ToastTone::Success, "Graphics maxed out", "Use Restore below to go back to your original settings.");
                else
                    PushToast(ToastTone::Error, "Could not apply graphics", error);
            }
            SkipTop(area, m.x3l);
        }
    }

    DrawGraphicsPanel(area, context, settings_.enabled && settings_.grass
        ? "These settings are only for UE6 Style and UE6 Offline. Your normal ones come back when you switch to Unreal Engine 3. Lower presets hide the tall grass."
        : settings_.enabled ? "These settings are only for UE6 Style and UE6 Offline. Your normal ones come back when you switch to Unreal Engine 3."
                            : "These are your normal settings. UE6 Style and UE6 Offline keep their own, so you can switch back at any time.");
    SkipTop(area, PageBottomPadding());
    ReserveTo(area.Min.y);
    EndScrollArea();
}
}  // namespace rs::ui
