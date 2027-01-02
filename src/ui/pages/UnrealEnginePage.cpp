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

struct Mark { const char* text; BadgeTone tone; };
// The same rows on every card, so they can be compared line by line.
constexpr const char* kRows[] = {"How it works", "Ray traced", "Ray marched", "Other changes", "Limits", "Needs", "FPS cost", "Play"};
constexpr int kRowCount = static_cast<int>(std::size(kRows)), kNeedsRow = 5;
struct Engine { const char* name; Mark marks[3]; const char* summary; const char* rows[kRowCount]; };

constexpr Mark kInspired{"Unreal Engine 6 inspired", BadgeTone::Accent}, kOfflineOnly{"Offline only", BadgeTone::Warning};
constexpr const char* kOfflinePlay = "Offline only: free play, training, bots, LAN and replays. The game runs without its anti-cheat, so online matches don't work.";

constexpr Engine kEngines[] = {
    {"Unreal Engine 3", {{"Default", BadgeTone::Neutral}},
     "The normal Rocket League look, just how Psyonix made it.",
     {"Most of the light is painted onto the arena ahead of time. Shadows are simple, and cars reflect a ready-made picture "
      "instead of what's really around them.",
      "Nothing.", "Nothing.", "None. RocketSwap leaves the graphics alone.", nullptr, nullptr, "None.", "Everywhere, online too."}},
    {"UE3 Style", {kInspired, {"Experimental", BadgeTone::Warning}},
     "Tall grass and film colors. The lighting stays the game's own.",
     {"Before each launch, RocketSwap swaps in changed copies of the arena and color files. Your original files come back when you close the game.",
      "Nothing.", "Nothing. Light, shadows and reflections work like in Unreal Engine 3.",
      "Tall 3D grass in 3 heights, up to 2.5 times taller than normal. Film colors with more contrast, deeper shadows and a softer glow. "
      "Softer painted squares on some pitches.",
      "A few arenas keep their normal grass or colors.", nullptr, "Some, mostly from the taller grass.", "Everywhere, online too."}},
    {"UE3 Ray Marched", {kInspired, kOfflineOnly},
     "UE3 Style plus new lighting, worked out from the picture on your screen.",
     {"RocketSwap knows how far away everything in the picture is. From each spot it walks rays through the picture in small steps until they "
      "bump into something. That tells it which light and color reach that spot. Ultra walks 8 light rays per spot, with 22 steps each. "
      "FSR 3 upscaling is optional.",
      "Nothing.",
      "Bounced light: green grass colors the bottom of a car. Contact shadows: soft shade under cars and in corners. "
      "Reflections: only on things that are shiny in the game, like cars, the ball and glass. Wet and smooth floors show cars, the ball, boost flames and bright signs, "
      "soft and blurry like real water. Light beams: dust under the lamps.",
      "Everything in UE3 Style, plus lamp glow, haze, a deeper sky and sharper details.",
      "It only knows what's on your screen. Things behind you, or hidden behind a car, can't show up in reflections or give off light. "
      "Sun shadows stay the game's own.",
      nullptr, "Medium. About 3 ms per frame at 1440p on a Radeon RX 9070 XT, so 240 FPS can drop to about 140.", kOfflinePlay}},
    {"UE3 Ray Tracing", {kInspired, kOfflineOnly, {"Extremely demanding", BadgeTone::Error}},
     "The look of UE3 Ray Marched, but light and shadows follow real rays through a 3D copy of the arena.",
     {"RocketSwap rebuilds the arena, the cars and the ball as 3D shapes on your graphics card. Then it shoots rays from the picture through them, and "
      "the card's ray tracing hardware finds exactly what each ray hits. High shoots 2 light rays for every 4 pixels, Max shoots 6. "
      "The last frames are mixed in, so the light comes out smooth. FSR 3 upscaling is optional.",
      "Bounced light, also from things outside the picture, like the wall behind you. Soft contact shadows under cars, under the ball and in corners. "
      "Cars and the ball in puddles, soft and blurry like real water.",
      "All other reflections: on cars, the ball, glass and metal, and boost flames and bright signs on wet and smooth floors. Light beams under the lamps.",
      "Everything in UE3 Style, plus lamp glow, haze, a deeper sky and sharper details.",
      "It's not full path tracing, and sun shadows stay the game's own. Most reflections only show what's on your screen. "
      "Light from outside the picture uses the colors things had when you last saw them.",
      "A graphics card with DirectX Raytracing 1.1, like GeForce RTX, Radeon RX 6000 or newer, or Intel Arc.",
      "Very high, and extreme on Max. It can cut your FPS in half or worse, most of all at 1440p and 4K. Turn on FSR 3 upscaling to win a lot of it back.", kOfflinePlay}},
};
constexpr const char* kNoRays = "DirectX Raytracing 1.1. Your graphics card or its driver doesn't have it. A driver update can help on newer cards.";

float LabelWidth() {
    float width = 0.0f;
    for (const char* row : kRows) width = std::max(width, draw::TextSize(type::Role::Label, row).x);
    return std::ceil(width) + theme::M().lg;
}

const char* RowText(const Engine& engine, int row, bool disabled) { return disabled && row == kNeedsRow ? kNoRays : engine.rows[row]; }

float EngineCardHeight(float width, const Engine& engine, bool disabled) {
    const auto& m = theme::M();
    const float inner = width - m.xl * 2.0f;
    float height = m.xl * 2.0f + type::LineHeight(type::Role::SectionTitle) + m.xs + BadgeHeight() + m.sm +
                   draw::TextWrappedHeight(type::Role::BodyStrong, inner, engine.summary) + m.sm;
    for (int i = 0; i < kRowCount; ++i)
        if (const char* text = RowText(engine, i, disabled)) height += m.sm + draw::TextWrappedHeight(type::Role::Body, inner - LabelWidth(), text);
    return height;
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
    draw::TextIn(dl, type::Role::SectionTitle, TakeTop(inner, type::LineHeight(type::Role::SectionTitle)),
                 disabled ? c.textTertiary : c.textPrimary, engine.name, draw::Align::Left);
    SkipTop(inner, m.xs);
    const ImRect line = TakeTop(inner, BadgeHeight());
    float x = line.Min.x;
    const auto mark = [&](const char* text, BadgeTone tone) {
        BadgeOptions badge;
        badge.tone = tone;
        x += StatusBadge(ImVec2(x, line.Min.y), text, badge) + m.xxl;
    };
    for (const Mark& item : engine.marks) if (item.text) mark(item.text, disabled ? BadgeTone::Neutral : item.tone);
    if (disabled) mark("Not supported on this PC", BadgeTone::Error);
    SkipTop(inner, m.sm);
    const float label = LabelWidth();
    SkipTop(inner, draw::TextWrapped(dl, type::Role::BodyStrong, inner.Min, inner.GetWidth(), disabled ? c.textTertiary : c.textPrimary, engine.summary) + m.sm);
    for (int i = 0; i < kRowCount; ++i) {
        const char* text = RowText(engine, i, disabled);
        if (!text) continue;
        SkipTop(inner, m.sm);
        draw::TextWrapped(dl, type::Role::Label, inner.Min, label, disabled ? c.textDisabled : c.textTertiary, kRows[i]);
        SkipTop(inner, draw::TextWrapped(dl, type::Role::Body, ImVec2(inner.Min.x + label, inner.Min.y), inner.GetWidth() - label,
                                         disabled ? c.textTertiary : c.textSecondary, text));
    }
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
        const auto disabled = [&](int i) { return i == 3 && !raysWork_; };
        const int current = settings_.RayTracing() ? 3 : settings_.Offline() ? 2 : settings_.enabled ? 1 : 0;
        ImRect row;
        for (int i = 0; i < count; ++i) {
            if (i % columns == 0) {
                float height = 0.0f;
                for (int k = i; k < i + columns; ++k) height = std::max(height, EngineCardHeight(cardWidth, kEngines[k], disabled(k)));
                if (i) SkipTop(area, gap);
                row = TakeTop(area, std::ceil(height));
            }
            const float x = row.Min.x + static_cast<float>(i % columns) * (cardWidth + gap);
            const bool selected = current == i;
            static constexpr const char* ids[] = {"##engineUe3", "##engineUe6", "##engineOffline", "##engineRays"};
            if (EngineCard(ids[i], ImRect(x, row.Min.y, x + cardWidth, row.Max.y), kEngines[i], selected, disabled(i)) && !selected) {
                const auto before = settings_;
                settings_.enabled = i > 0;
                settings_.offline = i >= 2;
                settings_.rays = i == 3;
                if (save(before)) {
                    std::string text = i == 3 ? "Turned on for your next launch, without the anti-cheat. If it runs too slowly, pick UE3 Ray Marched instead."
                                     : i == 2 ? "Turned on for your next launch. RocketSwap starts the game without its anti-cheat."
                                     : i ? "Turned on for your next launch. The first launch takes a bit longer."
                                         : "Your next launch uses the normal look.";
                    auto tone = ToastTone::Success;
                    context.services.game->Refresh();
                    try {
                        switch (SwitchEngineGraphics(context.services.game->Status().running)) {
                            case graphics::EngineSwitch::Kept: text += " Your normal graphics settings are saved."; break;
                            case graphics::EngineSwitch::Switched:
                                text += i ? " The graphics settings for this look are back." : " Your normal graphics settings are back."; break;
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
        SectionHeading(TakeTop(area, SectionHeadingHeight("UE3 Style options", note, width) + m.md), "UE3 Style options", note);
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

        // --- UE3 Ray Marched and UE3 Ray Tracing --------------------------------------------------
        if (settings_.Offline()) {
            const bool rays = settings_.rays;
            const char* heading = rays ? "UE3 Ray Tracing options" : "UE3 Ray Marched options";
            const char* about = rays ? "Ray tracing is extremely demanding, so your FPS drops a lot, most of all at 1440p and 4K. Start with High and upscaling on Quality. "
                                       "Press F10 in the game to compare. If something looks wrong, press Ctrl+F10 to save a capture you can send us. "
                                       "To play online, pick another engine here first."
                                     : "Press F10 in the game to compare. If something looks wrong, press Ctrl+F10 to save a capture you can send us. "
                                       "To play online, pick another engine here first.";
            SectionHeading(TakeTop(area, SectionHeadingHeight(heading, about, width) + m.md), heading, about);
            const Row offlineRows[] = {
                rays ? Row{"Ray tracing quality", "High shoots 2 light rays for every 4 pixels, Max shoots 6. Max looks the cleanest and is the slowest."}
                     : Row{"Lighting quality", "How many rays every spot gets: 2, 4 or 8. More look smoother and cost more FPS."},
                {"Upscaling", "More FPS on every graphics card. The game draws a smaller picture, and the full size is rebuilt from the last few frames. Ultra Quality draws 77% "
                              "of the width and height, Quality 67%, Balanced 58% and Performance 50%. Native draws all of it: smoother edges, but no extra FPS."},
                {"Upscaler", "What rebuilds the picture. FSR 3 is made by AMD and keeps thin lines cleaner. RocketSwap's own is a little faster."},
                {"Switch the anti-cheat in Epic for me", "RocketSwap closes and reopens Epic before you play, and again after the game so online play works. "
                                                         "If this is off, you pick \"Launch without Anti-Cheat\" in Epic yourself."},
            };
            static const std::vector<std::string> qualities{"Balanced", "High", "Ultra"}, rayQualities{"High", "Max"},
                                                  upscaling{"Off", "Native", "Ultra Quality", "Quality", "Balanced", "Performance"},
                                                  upscalers{"FSR 3", "RocketSwap"};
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
            RowDivider(ImRect(second.Min.x, second.Max.y, second.Max.x, second.Max.y + 1.0f), m.xl);
            offlineChanged |= Dropdown("##offlineUpscaling", ListRow(second, offlineRows[1].title, offlineRows[1].detail, dropdownWidth, false, DropdownHeight()),
                                       upscaling, settings_.upscale);
            const ImRect third = TakeTop(box, ListRowHeight(offlineRows[2].detail, width - dropdownWidth - m.xl * 3.0f));
            RowDivider(ImRect(third.Min.x, third.Max.y, third.Max.x, third.Max.y + 1.0f), m.xl);
            offlineChanged |= Dropdown("##offlineUpscaler", ListRow(third, offlineRows[2].title, offlineRows[2].detail, dropdownWidth, false, DropdownHeight()),
                                       upscalers, settings_.upscaler);
            const ImRect fourth = TakeTop(box, ListRowHeight(offlineRows[3].detail, width - dropdownWidth - m.xl * 3.0f));
            offlineChanged |= Toggle(offlineRows[3].title, ListRow(fourth, offlineRows[3].title, offlineRows[3].detail, ToggleSize().x, false, ToggleSize().y),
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
            const char* detail = maxed ? "Every effect can show."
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
        ? "These settings are only for the 3 Unreal Engine 6 inspired looks. Your normal ones come back when you switch to Unreal Engine 3. Lower presets hide the tall grass."
        : settings_.enabled ? "These settings are only for the 3 Unreal Engine 6 inspired looks. Your normal ones come back when you switch to Unreal Engine 3."
                            : "These are your normal settings. The Unreal Engine 6 inspired looks keep their own, so you can switch back at any time.");
    SkipTop(area, PageBottomPadding());
    ReserveTo(area.Min.y);
    EndScrollArea();
}
}  // namespace rs::ui
