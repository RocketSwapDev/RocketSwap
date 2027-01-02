#include "ui/pages/UnrealEnginePage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

#include "backend/EpicAntiCheat.h"
#include "backend/OfflineGraphics.h"
#include "backend/QuickChat.h"
#include "ui/components/Button.h"
#include "ui/components/Dropdown.h"
#include "ui/components/GraphicsPanel.h"
#include "ui/components/KeyButton.h"
#include "ui/components/Panel.h"
#include "ui/components/StatusBadge.h"
#include "ui/components/Tabs.h"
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
// What you need to pick one. Everything else is on the How it works page.
constexpr const char* kShortRows[] = {"FPS cost", "Play", "Needs"};
constexpr int kShortCount = static_cast<int>(std::size(kShortRows)), kShortNeedsRow = 2;
struct Engine { const char* name; Mark marks[3]; const char* summary; const char* brief[kShortCount]; const char* rows[kRowCount]; };

constexpr Mark kInspired{"Unreal Engine 6 inspired", BadgeTone::Accent}, kOfflineOnly{"Offline only", BadgeTone::Warning};
constexpr const char* kOfflinePlay = "Offline only: free play, training, bots, LAN and replays. The game runs without its anti-cheat, so online matches don't work.";

constexpr Engine kEngines[] = {
    {"Unreal Engine 3", {{"Default", BadgeTone::Neutral}},
     "The normal Rocket League look, just how Psyonix made it.",
     {"None.", "Everywhere, online too.", nullptr},
     {"Most of the light is painted onto the arena ahead of time. Shadows are simple, and cars reflect a ready-made picture "
      "instead of what's really around them.",
      "Nothing.", "Nothing.", "None. RocketSwap leaves the graphics alone.", nullptr, nullptr, "None.", "Everywhere, online too."}},
    {"UE3 Style", {kInspired, {"Experimental", BadgeTone::Warning}},
     "Tall grass and film colors. The lighting stays the game's own.",
     {"Some, mostly from the taller grass.", "Everywhere, online too.", nullptr},
     {"Before each launch, RocketSwap swaps in changed copies of the arena and color files. Your original files come back when you close the game.",
      "Nothing.", "Nothing. Light, shadows and reflections work like in Unreal Engine 3.",
      "Tall 3D grass in 3 heights, up to 2.5 times taller than normal. Film colors with more contrast, deeper shadows and a softer glow. "
      "Softer painted squares on some pitches.",
      "A few arenas keep their normal grass or colors.", nullptr, "Some, mostly from the taller grass.", "Everywhere, online too."}},
    {"UE3 Ray Marched", {kInspired, kOfflineOnly},
     "UE3 Style plus new lighting, worked out from the picture on your screen.",
     {"Medium. 240 FPS can drop to about 140.", "Free play, training, bots, LAN and replays.", nullptr},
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
     {"Very high. It can cut your FPS in half or worse.", "Free play, training, bots, LAN and replays.",
      "A graphics card with DirectX Raytracing 1.1."},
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

struct CardRow { const char* label; const char* text; };
std::vector<CardRow> CardRows(const Engine& engine, bool full, bool disabled) {
    std::vector<CardRow> rows;
    for (int i = 0; i < (full ? kRowCount : kShortCount); ++i) {
        const char* text = disabled && i == (full ? kNeedsRow : kShortNeedsRow) ? kNoRays : full ? engine.rows[i] : engine.brief[i];
        if (text) rows.push_back({full ? kRows[i] : kShortRows[i], text});
    }
    return rows;
}

float LabelWidth(bool full) {
    float width = 0.0f;
    for (int i = 0; i < (full ? kRowCount : kShortCount); ++i)
        width = std::max(width, draw::TextSize(type::Role::Label, full ? kRows[i] : kShortRows[i]).x);
    return std::ceil(width) + theme::M().lg;
}

float EngineCardHeight(float width, const Engine& engine, bool full, bool disabled) {
    const auto& m = theme::M();
    const float inner = width - m.xl * 2.0f, label = LabelWidth(full);
    float height = m.xl * 2.0f + type::LineHeight(type::Role::SectionTitle) + m.xs + BadgeHeight() + m.sm +
                   draw::TextWrappedHeight(type::Role::BodyStrong, inner, engine.summary) + m.sm;
    for (const CardRow& row : CardRows(engine, full, disabled)) height += m.sm + draw::TextWrappedHeight(type::Role::Body, inner - label, row.text);
    return height;
}

// The short card is a button. The full one is only there to read.
bool EngineCard(const char* id, const ImRect& bounds, const Engine& engine, bool full, bool selected, bool disabled) {
    const auto& c = theme::C();
    const auto& m = theme::M();
    Interaction state;
    if (full) {
        state.bounds = Snap(bounds);
        if (!InView(state.bounds)) return false;
    } else {
        state = Interactive(id, Snap(bounds), disabled);
        if (!state.visible) return false;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    draw::Rect(dl, state.bounds, selected ? c.accentSubtle : theme::Mix(c.surface, c.surfaceHover, state.hover), m.radiusLg);
    draw::RectOutline(dl, state.bounds, selected ? c.accent : theme::Mix(c.border, c.borderStrong, state.hover), m.radiusLg,
                      selected ? m.borderWidth * 1.6f : m.borderWidth);
    draw::FocusRing(dl, state.bounds, m.radiusLg, state.focus);
    ImRect inner = Inset(state.bounds, m.xl);
    ImRect top = TakeTop(inner, type::LineHeight(type::Role::SectionTitle));
    if (selected) {
        icons::DrawCentered(dl, icons::Icon::CheckCircle, {top.Max.x - m.iconLg * 0.5f, top.GetCenter().y}, m.iconLg, c.accent);
        top.Max.x -= m.iconLg + m.md;
    }
    draw::TextIn(dl, type::Role::SectionTitle, top, disabled ? c.textTertiary : c.textPrimary, engine.name, draw::Align::Left);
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
    const float label = LabelWidth(full);
    SkipTop(inner, draw::TextWrapped(dl, type::Role::BodyStrong, inner.Min, inner.GetWidth(), disabled ? c.textTertiary : c.textPrimary, engine.summary) + m.sm);
    for (const CardRow& row : CardRows(engine, full, disabled)) {
        SkipTop(inner, m.sm);
        draw::TextWrapped(dl, type::Role::Label, inner.Min, label, disabled ? c.textDisabled : c.textTertiary, row.label);
        SkipTop(inner, draw::TextWrapped(dl, type::Role::Body, ImVec2(inner.Min.x + label, inner.Min.y), inner.GetWidth() - label,
                                         disabled ? c.textTertiary : c.textSecondary, row.text));
    }
    return state.pressed;
}

// All four looks, two next to each other when there's room. Returns the one that was clicked, or -1.
int EngineCards(ImRect& area, bool full, int current, bool raysWork) {
    constexpr int count = static_cast<int>(std::size(kEngines));
    const float width = area.GetWidth(), gap = theme::M().md;
    const int columns = width >= 700.0f * theme::Active().scale() ? 2 : 1;
    const float cardWidth = (width - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    const auto disabled = [&](int i) { return i == 3 && !raysWork; };
    int clicked = -1;
    ImRect row;
    for (int i = 0; i < count; ++i) {
        if (i % columns == 0) {
            float height = 0.0f;
            for (int k = i; k < i + columns; ++k) height = std::max(height, EngineCardHeight(cardWidth, kEngines[k], full, disabled(k)));
            if (i) SkipTop(area, gap);
            row = TakeTop(area, std::ceil(height));
        }
        const float x = row.Min.x + static_cast<float>(i % columns) * (cardWidth + gap);
        static constexpr const char* ids[] = {"##engineUe3", "##engineUe6", "##engineOffline", "##engineRays"};
        if (EngineCard(ids[i], ImRect(x, row.Min.y, x + cardWidth, row.Max.y), kEngines[i], full, current == i, disabled(i))) clicked = i;
    }
    return clicked;
}

int CurrentEngine(const backend::EngineStyleSettings& s) { return s.RayTracing() ? 3 : s.Offline() ? 2 : s.enabled ? 1 : 0; }

// A panel of settings rows. Each row asks for its control's box with Next().
struct Row { const char* title; const char* detail; };
class Rows {
public:
    Rows(ImRect& area, std::initializer_list<Row> rows, float control) : control_(control), width_(area.GetWidth()), rows_(rows) {
        float total = 0.0f;
        for (const Row& row : rows_) total += Height(row);
        const auto& m = theme::M();
        panel_ = TakeTop(area, total + m.md * 2.0f);
        Surface(panel_);
        panel_ = Inset(panel_, 0.0f, m.md);
    }
    ImRect Next(ImVec2 control, bool disabled = false) {
        const Row& row = rows_[next_++];
        const ImRect bounds = TakeTop(panel_, Height(row));
        if (next_ < rows_.size()) RowDivider(ImRect(bounds.Min.x, bounds.Max.y, bounds.Max.x, bounds.Max.y + 1.0f), theme::M().xl);
        return ListRow(bounds, row.title, row.detail, control.x, disabled, control.y);
    }
private:
    float Height(const Row& row) const { return ListRowHeight(row.detail, width_ - control_ - theme::M().xl * 3.0f); }
    float control_, width_;
    std::vector<Row> rows_;
    size_t next_ = 0;
    ImRect panel_;
};

void Heading(ImRect& area, const char* title, const char* text) {
    SectionHeading(TakeTop(area, SectionHeadingHeight(title, text, area.GetWidth()) + theme::M().md), title, text);
}

float DropdownWidth(float width) { return std::min(190.0f * theme::Active().scale(), width * 0.42f); }

// One card with a button on the right.
bool ActionCard(ImRect& area, const char* id, const char* title, const char* detail, const char* label, bool disabled) {
    const auto& m = theme::M();
    ButtonOptions button;
    button.variant = ButtonVariant::Primary;
    button.size = ButtonSize::Medium;
    button.disabled = disabled;
    const float buttonWidth = ButtonWidth(label, button);
    const float height = std::max(ListRowHeight(detail, area.GetWidth() - buttonWidth - m.xl * 3.0f), ButtonHeight(button.size) + m.md * 2.0f);
    ImRect card = TakeTop(area, height + m.md * 2.0f);
    Surface(card);
    card = Inset(card, 0.0f, m.md);
    return Button(id, ListRow(card, title, detail, buttonWidth, false, ButtonHeight(button.size)), label, button);
}

struct Scaling { const char* name; const char* size; const char* detail; };
constexpr Scaling kScaling[] = {
    {"Off", "100%", "The game draws the full picture, like always."},
    {"Native", "100%", "The full picture with smoother edges. No extra FPS."},
    {"Ultra Quality", "77%", "Hard to tell from the full picture, with a bit more FPS."},
    {"Quality", "67%", "The best place to start. A lot more FPS and still sharp."},
    {"Balanced", "58%", "More FPS, but thin lines get softer."},
    {"Performance", "50%", "The most FPS and the softest picture. Works best at 4K."},
};

// A list to pick one upscaling mode from. Returns true when it changed.
bool ScalingList(ImRect& area, int& selected) {
    const auto& c = theme::C();
    const auto& m = theme::M();
    const float rowHeight = ListRowHeight(kScaling[0].detail, 1.0e4f);
    ImRect panel = TakeTop(area, rowHeight * static_cast<float>(std::size(kScaling)) + m.md * 2.0f);
    Surface(panel);
    panel = Inset(panel, 0.0f, m.md);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool changed = false;
    for (int i = 0; i < static_cast<int>(std::size(kScaling)); ++i) {
        const ImRect bounds = TakeTop(panel, rowHeight);
        ImGui::PushID(i);
        const Interaction state = Interactive("##scaling", Inset(bounds, m.md, m.xxs));
        ImGui::PopID();
        if (state.pressed && selected != i) {
            selected = i;
            changed = true;
        }
        if (!state.visible) continue;
        const bool on = selected == i;
        draw::Rect(dl, state.bounds, on ? c.accentSubtle : theme::WithAlpha(c.surfaceHover, state.hover), m.radiusSm);
        draw::FocusRing(dl, state.bounds, m.radiusSm, state.focus);
        ImRect inner = Inset(state.bounds, m.md, 0.0f);
        const ImVec2 dot(inner.Min.x + m.iconMd * 0.5f, inner.GetCenter().y);
        dl->AddCircle(dot, m.iconMd * 0.5f - 1.0f, on ? c.accent : theme::Mix(c.borderStrong, c.textTertiary, state.hover), 0, m.borderWidth * 1.5f);
        if (on) dl->AddCircleFilled(dot, m.iconMd * 0.22f, c.accent);
        inner.Min.x += m.iconMd + m.lg;
        const ImRect size = TakeRight(inner, 52.0f * theme::Active().scale());
        draw::TextIn(dl, type::Role::BodyStrong, size, on ? c.accent : c.textSecondary, kScaling[i].size, draw::Align::Right);
        const float title = type::LineHeight(type::Role::BodyStrong), detail = type::LineHeight(type::Role::Secondary);
        const float y = std::round(inner.GetCenter().y - (title + m.xxs + detail) * 0.5f);
        draw::Text(dl, type::Role::BodyStrong, {inner.Min.x, y}, c.textPrimary, kScaling[i].name);
        draw::TextIn(dl, type::Role::Secondary, ImRect(inner.Min.x, y + title + m.xxs, inner.Max.x, y + title + m.xxs + detail), c.textSecondary, kScaling[i].detail);
    }
    return changed;
}

}  // namespace

bool UnrealEnginePage::Save(const backend::EngineStyleSettings& before) {
    std::string error;
    if (backend::SaveEngineStyle(settings_, error)) return true;
    settings_ = before;
    PushToast(ToastTone::Error, "Unreal Engine", error);
    return false;
}

void UnrealEnginePage::Draw(const ImRect& content, PageContext& context) {
    const auto& m = theme::M();
    const float scale = theme::Active().scale();
    // Read the saved choice when the page opens; the launch prompt can change it too.
    const int frame = ImGui::GetFrameCount();
    if (frame - lastFrame_ > 1) {
        settings_ = backend::LoadEngineStyle();
        banner_.Restart();
    }
    if (lastFrame_ < 0) rayCheck_ = std::async(std::launch::async, backend::RayTracingSupported);
    if (rayCheck_.valid() && rayCheck_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) raysWork_ = rayCheck_.get();
    lastFrame_ = frame;
    if (context.requestedSection >= 0 && context.requestedSection < TabCount) tab_ = context.requestedSection;

    const float columnWidth = 1040.0f * scale;
    ImRect head = PageContentRect(content, columnWidth);
    head.Min.y = content.Min.y + m.xl;
    banner_.Draw(TakeTop(head, std::round(std::clamp(content.GetHeight() * 0.2f, 104.0f * scale, 172.0f * scale))),
                 "Choose how Rocket League looks. Your choice applies the next time you launch.", context);
    SkipTop(head, m.sm);
    static const std::vector<TabItem> tabs{{"Engine"}, {"Style"}, {"Ray tracing"}, {"Upscaling"}, {"Graphics"}, {"How it works"}};
    Tabs("##unrealEngineTabs", TakeTop(head, TabsHeight()), tabs, tab_);

    // Every page keeps its own place.
    ImGui::PushID(tab_);
    const ImRect body(content.Min.x, head.Min.y, content.Max.x, content.Max.y);
    ImGui::SetCursorScreenPos(body.Min);
    if (BeginScrollArea("##unrealEngineScroll", body.GetSize())) {
        ImRect area = PageColumn(body.GetWidth(), columnWidth);
        area.Min.y += m.xl - m.pagePadY;
        switch (tab_) {
            case StyleTab: DrawStyle(area); break;
            case RaysTab: DrawRays(area); break;
            case UpscalingTab: DrawUpscaling(area); break;
            case GraphicsTab: DrawGraphics(area, context); break;
            case DetailsTab: DrawDetails(area); break;
            default: DrawEngines(area, context); break;
        }
        SkipTop(area, PageBottomPadding());
        ReserveTo(area.Min.y);
    }
    EndScrollArea();
    ImGui::PopID();
}

void UnrealEnginePage::Select(int engine, PageContext& context) {
    const auto before = settings_;
    settings_.enabled = engine > 0;
    settings_.offline = engine >= 2;
    settings_.rays = engine == 3;
    if (!Save(before)) return;
    std::string text = engine == 3 ? "Turned on for your next launch, without the anti-cheat. If it runs too slowly, pick UE3 Ray Marched instead."
                     : engine == 2 ? "Turned on for your next launch. RocketSwap starts the game without its anti-cheat."
                     : engine ? "Turned on for your next launch. The first launch takes a bit longer."
                              : "Your next launch uses the normal look.";
    auto tone = ToastTone::Success;
    context.services.game->Refresh();
    try {
        switch (SwitchEngineGraphics(context.services.game->Status().running)) {
            case graphics::EngineSwitch::Kept: text += " Your normal graphics settings are saved."; break;
            case graphics::EngineSwitch::Switched:
                text += engine ? " The graphics settings for this look are back." : " Your normal graphics settings are back."; break;
            case graphics::EngineSwitch::Waiting: text += " Your graphics settings switch when you close Rocket League."; break;
            case graphics::EngineSwitch::None: break;
        }
    } catch (const std::exception& e) {
        tone = ToastTone::Warning;
        text = std::string("Your graphics settings did not switch. ") + e.what();
    }
    PushToast(tone, kEngines[engine].name, text);
}

void UnrealEnginePage::DrawEngines(ImRect& area, PageContext& context) {
    const auto& m = theme::M();
    DrawEpic(area, context);
    const int current = CurrentEngine(settings_);
    if (const int clicked = EngineCards(area, false, current, raysWork_); clicked >= 0 && clicked != current) Select(clicked, context);
    SkipTop(area, m.lg);
    ButtonOptions more;
    more.trailingIcon = icons::Icon::ArrowRight;
    const char* label = "See how each look works";
    ImRect line = TakeTop(area, ButtonHeight(more.size));
    if (Button("##engineDetails", TakeLeft(line, ButtonWidth(label, more)), label, more)) tab_ = DetailsTab;
}

// Epic without the anti-cheat
void UnrealEnginePage::DrawEpic(ImRect& area, PageContext& context) {
    if (ImGui::GetTime() >= epicCheck_) {
        epicCheck_ = ImGui::GetTime() + 2.0;
        epicOff_ = backend::EpicAntiCheatIsOff();
        gameRuns_ = context.services.game->Status().running;
    }
    const bool working = backend::EpicAntiCheatBusy();
    if (!epicOff_ && !working) return;
    if (ActionCard(area, "##epicAntiCheat", "Epic starts Rocket League without its anti-cheat",
                   gameRuns_ ? "You can't play online like this. Close Rocket League first, then turn it back on here."
                             : "You can't play online like this. Turning it back on takes -noeac out of Epic's launch options and restarts Epic.",
                   working ? "Restarting Epic..." : "Turn it back on", working || gameRuns_)) {
        backend::TurnEpicAntiCheatOn();
        epicCheck_ = 0.0;
    }
    SkipTop(area, theme::M().xl);
}

// Shown where the options only work with another look.
void UnrealEnginePage::PickFirst(ImRect& area, const char* title, const char* detail) {
    if (ActionCard(area, "##pickFirst", title, detail, "Pick a look", false)) tab_ = EngineTab;
}

void UnrealEnginePage::DrawStyle(ImRect& area) {
    if (!settings_.enabled)
        return PickFirst(area, "Unreal Engine 3 has no style options", "Tall grass and film colors come with the 3 looks inspired by Unreal Engine 6.");
    Heading(area, "Style", "Rocket League still runs on Unreal Engine 3. This only changes how it looks on your PC, and it can lower your FPS. "
                           "A few arenas keep their normal grass or colors.");
    static const std::vector<std::string> heights{"Short", "Medium", "Tall"};
    static constexpr int units[] = {11, 15, 20};
    const float dropdown = DropdownWidth(area.GetWidth());
    Rows rows(area, {
        {"Tall 3D grass", "Also softens the painted squares on some pitches. Needs Detail mode on High, which is on the Graphics page."},
        {"Grass height", "Tall grass can hide part of low cars."},
        {"Film colors", "More contrast, deeper shadows and a softer glow."},
    }, dropdown);
    const auto before = settings_;
    bool changed = Toggle("##tallGrass", rows.Next(ToggleSize()), settings_.grass);
    int selected = 0;
    for (int option = 1; option < 3; ++option)
        if (std::abs(settings_.height - units[option]) < std::abs(settings_.height - units[selected])) selected = option;
    DropdownOptions options;
    options.disabled = !settings_.grass;
    if (Dropdown("##grassHeight", rows.Next({dropdown, DropdownHeight()}, options.disabled), heights, selected, options)) {
        settings_.height = units[selected];
        changed = true;
    }
    changed |= Toggle("##filmColors", rows.Next(ToggleSize()), settings_.colors);
    if (changed) Save(before);
}

// UE3 Ray Marched and UE3 Ray Tracing
void UnrealEnginePage::DrawRays(ImRect& area) {
    if (!settings_.Offline())
        return PickFirst(area, "Your look has no ray tracing options", "They come with UE3 Ray Marched and UE3 Ray Tracing.");
    const auto& m = theme::M();
    const bool rays = settings_.rays;
    Heading(area, rays ? "UE3 Ray Tracing" : "UE3 Ray Marched",
            rays ? "Ray tracing is extremely demanding, so your FPS drops a lot, most of all at 1440p and 4K. Start with High, and turn on Upscaling."
                 : "To play online, pick Unreal Engine 3 or UE3 Style on the Engine page first.");
    static const std::vector<std::string> qualities{"Balanced", "High", "Ultra"}, rayQualities{"High", "Max"};
    const float dropdown = DropdownWidth(area.GetWidth());
    Rows rows(area, {
        rays ? Row{"Ray tracing quality", "High shoots 2 light rays for every 4 pixels, Max shoots 6. Max looks the cleanest and is the slowest."}
             : Row{"Lighting quality", "How many rays every spot gets: 2, 4 or 8. More look smoother and cost more FPS."},
        {"Switch the anti-cheat in Epic for me", "RocketSwap closes and reopens Epic before you play, and again after the game so online play works. "
                                                 "If this is off, you pick \"Launch without Anti-Cheat\" in Epic yourself."},
    }, dropdown);
    const auto before = settings_;
    bool changed = Dropdown("##offlineQuality", rows.Next({dropdown, DropdownHeight()}), rays ? rayQualities : qualities,
                            rays ? settings_.rayQuality : settings_.offlineQuality);
    changed |= Toggle("##epicAuto", rows.Next(ToggleSize()), settings_.epicAuto);
    if (changed) Save(before);
    SkipTop(area, m.x3l);

    Heading(area, "Keys in the game", nullptr);
    const auto capture = [&] { return "Ctrl + " + backend::quickchat::KeyName(settings_.compareKey); };
    const float keyWidth = KeyButtonWidth(settings_.compareKey);
    Rows help(area, {
        {"Compare", "Turns the new light off and on again. Click the key to pick another one."},
        {"Something looks wrong", "Saves a capture you can send us. It's always Ctrl and the key above."},
    }, std::max(keyWidth, draw::TextSize(type::Role::BodyStrong, capture().c_str()).x + m.xl));
    if (KeyButton("##compareKey", help.Next({keyWidth, KeyButtonHeight()}), settings_.compareKey) && Save(before))
        backend::ChangeCompareKey(settings_.compareKey);
    const std::string key = capture();
    const ImRect cap = help.Next({draw::TextSize(type::Role::BodyStrong, key.c_str()).x + m.xl, m.controlSm});
    draw::Panel(ImGui::GetWindowDrawList(), cap, theme::C().surfaceRaised, theme::C().border, m.radiusSm);
    draw::TextIn(ImGui::GetWindowDrawList(), type::Role::BodyStrong, cap, theme::C().textPrimary, key.c_str(), draw::Align::Center);
}

void UnrealEnginePage::DrawUpscaling(ImRect& area) {
    if (!settings_.Offline())
        return PickFirst(area, "Your look has no upscaling", "It comes with UE3 Ray Marched and UE3 Ray Tracing, and gives you a lot of FPS back.");
    Heading(area, "Upscaling", "The game draws a smaller picture, and the full size is rebuilt from the last few frames. That gives more FPS on every graphics card. "
                               "The number shows how much of the width and height the game draws.");
    const auto before = settings_;
    bool changed = ScalingList(area, settings_.upscale);
    SkipTop(area, theme::M().xl);
    static const std::vector<std::string> upscalers{"FSR 3", "RocketSwap"};
    const float dropdown = DropdownWidth(area.GetWidth());
    Rows rows(area, {{"Upscaler", "What rebuilds the picture. FSR 3 is made by AMD and keeps thin lines cleaner. RocketSwap's own is a little faster."}}, dropdown);
    DropdownOptions options;
    options.disabled = settings_.upscale == 0;
    changed |= Dropdown("##offlineUpscaler", rows.Next({dropdown, DropdownHeight()}, options.disabled), upscalers, settings_.upscaler, options);
    if (changed) Save(before);
}

void UnrealEnginePage::DrawGraphics(ImRect& area, PageContext& context) {
    const auto& m = theme::M();
    if (settings_.enabled) {
        if (const auto level = CurrentGraphicsLevel(); level != GraphicsLevel::Unknown) {
            context.services.game->Refresh();
            const bool running = context.services.game->Status().running, maxed = level == GraphicsLevel::Max;
            if (ActionCard(area, "##maxGraphics", maxed ? "Your graphics are maxed out" : "Your graphics aren't maxed out",
                           maxed ? "Every effect can show."
                           : running ? "Close Rocket League first, then max them out here."
                                     : "Sets every option below to its highest. Your original settings are backed up first.",
                           maxed ? "Maxed out" : "Max out graphics", maxed || running)) {
                std::string error;
                if (MaxOutGraphics(running, error))
                    PushToast(ToastTone::Success, "Graphics maxed out", "Use Restore below to go back to your original settings.");
                else
                    PushToast(ToastTone::Error, "Could not apply graphics", error);
            }
            SkipTop(area, m.md);
        }
        Rows rows(area, {{"Offer max graphics before launching", "Asks once per launch while your graphics aren't maxed out."}}, ToggleSize().x);
        const auto before = settings_;
        if (Toggle("##askGraphics", rows.Next(ToggleSize()), settings_.askGraphics)) Save(before);
        SkipTop(area, m.x3l);
    }
    DrawGraphicsPanel(area, context, settings_.enabled && settings_.grass
        ? "These settings are only for the 3 Unreal Engine 6 inspired looks. Your normal ones come back when you switch to Unreal Engine 3. Lower presets hide the tall grass."
        : settings_.enabled ? "These settings are only for the 3 Unreal Engine 6 inspired looks. Your normal ones come back when you switch to Unreal Engine 3."
                            : "These are your normal settings. The Unreal Engine 6 inspired looks keep their own, so you can switch back at any time.");
}

void UnrealEnginePage::DrawDetails(ImRect& area) {
    Heading(area, "How each look works", "Every card has the same lines, so you can compare them. The highlighted one is yours.");
    EngineCards(area, true, CurrentEngine(settings_), raysWork_);
}

}  // namespace rs::ui
