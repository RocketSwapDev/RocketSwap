#include "ui/Shell.h"
#include "ui/components/SearchField.h"
#include "ui/navigation/FeatureSearch.h"

#include <algorithm>
#include <cmath>

#include "ui/components/Toast.h"
#include "ui/components/CratesModal.h"
#include "ui/components/DonationReminderModal.h"
#include "ui/components/HolidayEventModal.h"
#include "ui/components/NewYear.h"
#include "backend/ArenaColors.h"
#include "backend/CarColors.h"
#include "ui/components/Button.h"
#include "ui/components/Tooltip.h"
#include "ui/core/Anim.h"
#include "ui/core/AnimatedBackground.h"
#include "ui/components/IconButton.h"
#include "ui/core/Draw.h"
#include "ui/core/Layout.h"
#include "ui/core/Widget.h"
#include "ui/navigation/Navigation.h"
#include "ui/navigation/Sidebar.h"
#include "ui/pages/DashboardPage.h"
#include "ui/pages/ConsolePage.h"
#include "ui/pages/CustomTexturesPage.h"
#include "ui/pages/DecalStudioPage.h"
#include "ui/pages/CarColorsPage.h"
#include "ui/pages/EquipItemsPage.h"
#include "ui/pages/FakeFriendsPage.h"
#include "ui/pages/ItemSwappingPage.h"
#include "ui/pages/LaunchPage.h"
#include "ui/pages/MiscellaneousPage.h"
#include "ui/pages/NameSpoofingPage.h"
#include "ui/pages/RankSpoofingPage.h"
#include "ui/pages/OverlaysPage.h"
#include "ui/pages/PresetsPage.h"
#include "ui/pages/RLBotPage.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/TitlesPage.h"
#include "ui/pages/TrackerPage.h"
#include "ui/pages/UpdatesPage.h"
#include "ui/pages/CratesPage.h"
#include "ui/pages/DonationsPage.h"
#include "ui/pages/WorkshopMapsPage.h"
#include "ui/theme/Theme.h"
#include "ui/theme/Typography.h"
#include "app/Localization.h"
#include "app/UpdateService.h"

namespace rs::ui {
namespace {

// Window buttons follow the platform's proportions so muscle memory still
// works, but take our colours and stroke weight.
constexpr float kChromeButtonWidth = 42.0f;
constexpr float kSplitChromeButtonWidth = 34.0f;  // grouped in one rounded box

struct ChromeButton {
    icons::Icon icon;
    const char* id;
    const char* tooltip;
    bool danger;
};

}  // namespace

Shell::Shell() = default;
Shell::~Shell() = default;

void Shell::Shutdown() {
    for (auto& page : pages_) page.reset();
    context_.services = {};
}

void Shell::Initialize(const backend::ServiceHub& services, app::AppState* state,
                       platform::TextureStore* textures, platform::Win32Window* window,
                       std::string assetsDir, platform::D3D11Renderer* renderer) {
    context_.services = services;
    context_.state = state;
    context_.textures = textures;
    context_.renderer = renderer;
    context_.assetsDir = std::move(assetsDir);
    window_ = window;
    donationReminder_.Initialize();
    holidayEvent_.Initialize();
    brandingPrompt_.Initialize();
    cratesAnnouncement_.Initialize();
    lastWindowIcon_ = app::HolidayEvent::AppBranding().icon;

    using app::PageId;
    pages_[static_cast<size_t>(PageId::Dashboard)] = std::make_unique<DashboardPage>();
    pages_[static_cast<size_t>(PageId::ItemSwapping)] = std::make_unique<ItemSwappingPage>();
    pages_[static_cast<size_t>(PageId::Spawning)] = std::make_unique<EquipItemsPage>();
    pages_[static_cast<size_t>(PageId::EquipItems)] = std::make_unique<EquipItemsPage>();
    pages_[static_cast<size_t>(PageId::Titles)] = std::make_unique<TitlesPage>();
    pages_[static_cast<size_t>(PageId::RankSpoofing)] = std::make_unique<RankSpoofingPage>();
    pages_[static_cast<size_t>(PageId::SeasonRewards)] = std::make_unique<RankSpoofingPage>(true);
    pages_[static_cast<size_t>(PageId::NameSpoofing)] = std::make_unique<NameSpoofingPage>();
    pages_[static_cast<size_t>(PageId::FakeFriends)] = std::make_unique<FakeFriendsPage>();
    pages_[static_cast<size_t>(PageId::CustomTextures)] = std::make_unique<CustomTexturesPage>();
    pages_[static_cast<size_t>(PageId::DecalStudio)] = std::make_unique<DecalStudioPage>();
    pages_[static_cast<size_t>(PageId::CarColors)] = std::make_unique<CarColorsPage>();
    pages_[static_cast<size_t>(PageId::Miscellaneous)] = std::make_unique<MiscellaneousPage>();
    pages_[static_cast<size_t>(PageId::WorkshopMaps)] = std::make_unique<WorkshopMapsPage>();
    pages_[static_cast<size_t>(PageId::RLBot)] = std::make_unique<RLBotPage>();
    pages_[static_cast<size_t>(PageId::Tracker)] = std::make_unique<TrackerPage>();
    pages_[static_cast<size_t>(PageId::Overlays)] = std::make_unique<OverlaysPage>();
    pages_[static_cast<size_t>(PageId::InputOverlay)] = std::make_unique<InputOverlayPage>();
    pages_[static_cast<size_t>(PageId::Console)] = std::make_unique<ConsolePage>();
    pages_[static_cast<size_t>(PageId::Presets)] = std::make_unique<PresetsPage>();
    pages_[static_cast<size_t>(PageId::Updates)] = std::make_unique<UpdatesPage>();
    pages_[static_cast<size_t>(PageId::Donations)] = std::make_unique<DonationsPage>();
    pages_[static_cast<size_t>(PageId::Crates)] = std::make_unique<CratesPage>();
    pages_[static_cast<size_t>(PageId::Launch)] = std::make_unique<LaunchPage>();
    pages_[static_cast<size_t>(PageId::Settings)] = std::make_unique<SettingsPage>();
}

void Shell::Draw() {
    app::AppState& state = *context_.state;
    const theme::Palette& c = theme::C();
    const theme::Metrics& m = theme::M();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, c.canvas);

    ImGui::Begin("##shell", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoNavFocus);

    const ImRect root(viewport->Pos,
                      ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y));

    ImRect layout = root;
    const ImRect topBar = TakeTop(layout, m.topBarHeight);
    DrawWindowChrome(topBar);
    DrawFeatureSearch(topBar);

    const ImRect sidebarRect = TakeLeft(layout, SidebarWidth(state));
    Sidebar(sidebarRect, context_);

    const auto newYear = app::NewYear::Now();
    const int background = state.preferences.animatedBackground;
    if (background > 0)
        DrawAnimatedBackground(ImGui::GetWindowDrawList(), layout, ImGui::GetTime(),
                               background);

    const auto icon = app::HolidayEvent::AppBranding().icon;
    if (window_ != nullptr && icon != lastWindowIcon_) {
        lastWindowIcon_ = icon;
        std::wstring iconPath;
        if (icon) {
            std::error_code icoEc;
            const auto candidate = std::filesystem::u8path(context_.assetsDir) / L"images" / icon;
            if (std::filesystem::is_regular_file(candidate, icoEc)) {
                iconPath = candidate.wstring();
            }
        }
        window_->SetIconPath(iconPath);
    }

    // The big fireworks play at midnight, and once more when RocketSwap opens on January 1 or 2.
    if (!newYear.celebrating()) newYearShowStart_ = -1.0;
    else if (newYearShowStart_ < 0.0) newYearShowStart_ = ImGui::GetTime();
    if (newYear.year) {
        const ImRect banner = TakeTop(layout, std::round(kNewYearBannerHeight * theme::Active().scale()));
        const auto action = DrawNewYearBanner(banner, newYear, newYearShowStart_, app::HolidayEvent::IsActive(), context_);
        if (action == NewYearBannerAction::Event) holidayEvent_.OpenManually();
        if (action == NewYearBannerAction::Branding) brandingPrompt_.OpenManually(app::BrandingSeason::NewYear);
    } else if (app::HolidayEvent::IsActive() || app::HolidayEvent::IsChristmasSeason()) {
        const ImRect eventBanner = TakeTop(layout, std::round(48.0f * theme::Active().scale()));
        DrawHolidayEventBanner(eventBanner, holidayEvent_, brandingPrompt_, context_);
    }

    if (!state.availableUpdateVersion.empty()) {
        const ImRect banner = TakeTop(layout, std::round(62.0f * theme::Active().scale()));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        draw::Rect(dl, banner, c.warningSubtle);
        draw::HDivider(dl, banner.Min.x, banner.Max.x, banner.Max.y - m.borderWidth,
                       c.warningBorder);
        ImRect inner = Inset(banner, m.xl, m.md);
        ButtonOptions view; view.variant = ButtonVariant::Primary;
        const ImRect action = TakeRight(inner, std::max(ButtonWidth("View update", view),
            std::round(118.0f * theme::Active().scale())));
        inner.Max.x -= m.lg;
        const std::string message = "RocketSwap " + state.availableUpdateVersion +
            " is available. You're using " + app::UpdateService::CurrentVersion() + ".";
        draw::TextIn(dl, type::Role::BodyStrong, inner, c.textPrimary,
                     message.c_str(), draw::Align::Left);
        if (Button("##viewAvailableUpdate", action, "View update", view))
            state.Navigate(app::PageId::Updates);
    }

    if (app::ConsumeOpenRepair()) {
        state.settings.sectionIndex = 0;
        state.settings.autoStartRepair = true;
        state.Navigate(app::PageId::Settings);
    }

    DrawPage(layout);

    // Game launches and other feature dialogs take priority over event/donation popups.
    const bool canPresentOverlayModal = !context_.services.game->Status().running &&
        !backend::arenaColorsBusy.load() && !backend::carColorsBusy.load();
    DrawHolidayEventModal(holidayEvent_, context_, canPresentOverlayModal);
    DrawBrandingModal(brandingPrompt_, context_, canPresentOverlayModal);
    DrawCratesModal(cratesAnnouncement_, context_, canPresentOverlayModal);
    DrawDonationReminderModal(donationReminder_, canPresentOverlayModal);

    if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        ApplyNavigationShortcuts(state);

    // The whole top strip drags the window, except where a control sits under
    // the cursor. Computed after the UI so hover state is already resolved.
    if (window_ != nullptr) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool overStrip = mouse.y >= root.Min.y && mouse.y < topBar.Max.y &&
                               mouse.x >= root.Min.x && mouse.x < root.Max.x;
        const bool overControl = ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive() ||
                                 ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId |
                                                                 ImGuiPopupFlags_AnyPopupLevel);
        window_->SetCaptionHit(overStrip && !overControl);
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    DrawToasts();
    EndTooltipFrame();
}

void Shell::DrawWindowChrome(const ImRect& bounds) {
    const theme::Palette& c = theme::C();
    const theme::Metrics& m = theme::M();
    const float scale = theme::Active().scale();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    draw::Rect(dl, bounds, c.canvasDeep, 0.0f);
    const bool split = theme::Active().look().splitHeader;
    const float sidebarRight = bounds.Min.x + SidebarWidth(*context_.state);
    draw::HDivider(dl, split ? sidebarRight : bounds.Min.x, bounds.Max.x,
                   bounds.Max.y - m.borderWidth, c.borderSubtle);

    if (split) {
        // The sidebar column runs to the top of the window and holds the logo;
        // the page column starts with a breadcrumb.
        draw::VDivider(dl, sidebarRight - m.borderWidth, bounds.Min.y, bounds.Max.y, c.borderSubtle);
        const bool collapsed = context_.state->preferences.sidebarCollapsed;
        const float logoSize = std::round(22.0f * scale);
        const float logoX = collapsed ? std::round((bounds.Min.x + sidebarRight - logoSize) * 0.5f)
                                      : bounds.Min.x + m.xl;
        const float logoY = std::round(bounds.GetCenter().y - logoSize * 0.5f);
        const char* seasonal = app::HolidayEvent::AppBranding().titleLogo;
        const platform::Texture logo = context_.Image(seasonal ? seasonal : "images/logo.png");
        float textX = logoX;
        if (logo.valid()) {
            draw::ImageContain(dl, logo.id, logo.size,
                               ImRect(logoX, logoY, logoX + logoSize, logoY + logoSize));
            textX += logoSize + m.md;
        }
        if (!collapsed)
            draw::TextIn(dl, type::Role::SectionTitle, ImRect(textX, bounds.Min.y, sidebarRight, bounds.Max.y),
                         c.textPrimary, "RocketSwap", draw::Align::Left);

        ImRect crumb(sidebarRight + m.pagePadX, bounds.Min.y, FeatureSearchBox(bounds).Min.x - m.lg, bounds.Max.y);
        // Expanded, the toggle sits beside the logo; collapsed, it leads the breadcrumb.
        const float toggle = m.controlSm;
        const float toggleX = collapsed ? sidebarRight + m.md : sidebarRight - m.md - toggle;
        const float toggleY = std::round(bounds.GetCenter().y - toggle * 0.5f);
        IconButtonOptions toggleOptions;
        toggleOptions.size = ButtonSize::Small;
        toggleOptions.tooltip = collapsed ? "Expand sidebar" : "Collapse sidebar";
        if (collapsed) crumb.Min.x = toggleX + toggle + m.md;
        if (IconButton("##collapse", ImRect(toggleX, toggleY, toggleX + toggle, toggleY + toggle),
                       icons::Icon::PanelLeft, toggleOptions))
            context_.state->preferences.sidebarCollapsed = !collapsed;
        const app::PageId page = context_.state->page;
        const char* group = nullptr;
        for (const NavEntry& entry : NavEntries()) {
            if (entry.group) group = entry.group;
            if (entry.page == page) break;
            if (&entry == &NavEntries().back()) group = nullptr;  // opened from another page
        }
        if (group) {
            const char* label = app::Tr(group);
            const float labelW = draw::TextSize(type::Role::Secondary, label).x;
            const float slashW = draw::TextSize(type::Role::Secondary, "/").x;
            draw::TextIn(dl, type::Role::Secondary, crumb, c.textTertiary, label, draw::Align::Left);
            crumb.Min.x += labelW + m.md;
            draw::TextIn(dl, type::Role::Secondary, crumb, c.textDisabled, "/", draw::Align::Left);
            crumb.Min.x += slashW + m.md;
        }
        draw::TextIn(dl, type::Role::Label, crumb, c.textPrimary, app::PageTitle(page), draw::Align::Left);
    } else {
        float textX = bounds.Min.x + m.lg;
        if (const auto logo = app::HolidayEvent::AppBranding().titleLogo) {
            const platform::Texture seasonalLogo = context_.Image(logo);
            if (seasonalLogo.valid()) {
                const float iconSize = std::round(18.0f * scale);
                const float iconY = std::round((bounds.Min.y + bounds.Max.y - iconSize) * 0.5f);
                draw::ImageContain(dl, seasonalLogo.id, seasonalLogo.size,
                                   ImRect(textX, iconY, textX + iconSize, iconY + iconSize));
                textX += iconSize + m.sm;
            }
        }
        const float rocketW = type::Measure(type::Role::BodyStrong, "Rocket").x;
        draw::TextIn(dl, type::Role::BodyStrong,
                     ImRect(textX, bounds.Min.y, textX + rocketW, bounds.Max.y),
                     c.textPrimary, "Rocket", draw::Align::Left);
        draw::TextIn(dl, type::Role::BodyStrong,
                     ImRect(textX + rocketW, bounds.Min.y, bounds.Max.x, bounds.Max.y),
                     c.accent, "Swap", draw::Align::Left);
    }

    const float buttonWidth = std::round((split ? kSplitChromeButtonWidth : kChromeButtonWidth) * scale);

    if (window_ == nullptr) return;

    const bool maximized = window_->maximized();
    const ChromeButton buttons[] = {
        {split ? icons::Icon::Minus : icons::Icon::WindowMinimize, "##winMin", "Minimise", false},
        {split ? (maximized ? icons::Icon::ShrinkCorners : icons::Icon::ExpandCorners)
               : (maximized ? icons::Icon::WindowRestore : icons::Icon::WindowMaximize), "##winMax",
         maximized ? "Restore" : "Maximise", false},
        {split ? icons::Icon::Close : icons::Icon::WindowClose, "##winClose", "Close", true},
    };

    float x = bounds.Max.x;
    if (split) {
        x = std::round(bounds.Max.x - m.lg);
        draw::Panel(dl, ImRect(x - 3.0f * buttonWidth, bounds.Min.y + m.md, x, bounds.Max.y - m.md),
                    c.surface, c.borderSubtle, m.radiusSm);
    }
    RECT maximizeRect{0, 0, 0, 0};

    for (int i = 2; i >= 0; --i) {
        const ChromeButton& button = buttons[i];
        ImRect box(std::round(x - buttonWidth), bounds.Min.y, std::round(x), bounds.Max.y);
        const ImRect visual = split ? Inset(ImRect(box.Min.x, bounds.Min.y + m.md, box.Max.x, bounds.Max.y - m.md),
                                            std::round(3.0f * scale)) : box;
        // The window corner still closes, even though the button is drawn inset.
        if (split && i == 2) box.Max.x = bounds.Max.x;
        x -= buttonWidth;

        // The maximise button is hit-tested by the window so Windows can offer
        // its Snap Layouts flyout; its hover state comes back from there.
        const bool isMaximize = i == 1;
        Interaction state;
        if (!isMaximize) {
            state = Interactive(button.id, box);
        }

        const bool hovered = isMaximize ? window_->maximizeButtonHovered() : state.hovered;
        const float hover = anim::Value(ImGui::GetID(button.id), 18, hovered ? 1.0f : 0.0f,
                                        theme::Active().motion().hover);

        if (hover > 0.005f) {
            const ImU32 fill = button.danger ? theme::WithAlpha(c.error, hover * 0.92f)
                                             : theme::WithAlpha(c.surfaceHover, hover);
            draw::Rect(dl, visual, fill, split ? m.radiusSm - std::round(3.0f * scale) : 0.0f);
        }
        const ImU32 glyph =
            button.danger && hover > 0.5f
                ? theme::Hex(0xFFFFFF)
                : theme::Mix(c.textTertiary, c.textPrimary, hover);
        icons::DrawCentered(dl, button.icon, visual.GetCenter(), std::round((split ? 15.0f : 16.0f) * scale), glyph,
                            std::max(1.1f, 1.15f * scale));
        draw::FocusRing(dl, split ? visual : Inset(box, m.xs), m.radiusSm, state.focus);

        if (isMaximize) {
            maximizeRect = {static_cast<LONG>(box.Min.x), static_cast<LONG>(box.Min.y),
                            static_cast<LONG>(box.Max.x), static_cast<LONG>(box.Max.y)};
        } else if (state.pressed) {
            if (i == 0) {
                window_->Minimize();
            } else {
                window_->Close();
            }
        }
        if (!isMaximize) Tooltip(state, button.tooltip);
    }
    window_->SetMaximizeButtonRect(maximizeRect);
}

ImRect Shell::FeatureSearchBox(const ImRect& bar) const {
    const auto& m = theme::M();
    const float scale = theme::Active().scale();
    if (theme::Active().look().splitHeader) {
        const float right = std::round(bar.Max.x - 3.0f * std::round(kSplitChromeButtonWidth * scale) - m.lg - m.md);
        const float free = right - (bar.Min.x + SidebarWidth(*context_.state)) - 220.f * scale;
        const float width = std::clamp(free, 0.f, 260.f * scale);
        return ImRect(std::round(right - width), bar.Min.y + m.md, right, bar.Max.y - m.md);
    }
    const float width = std::min(400.f * scale, bar.GetWidth() - 320.f * scale);
    const float x = std::round(bar.GetCenter().x - width / 2);
    return ImRect(x, bar.Min.y + m.xs, x + width, bar.Max.y - m.xs);
}

void Shell::DrawFeatureSearch(const ImRect& bar) {
    const auto& m = theme::M();
    const auto& c = theme::C();
    const float scale = theme::Active().scale();
    const bool split = theme::Active().look().splitHeader;
    const ImRect box = FeatureSearchBox(bar);
    if (box.GetWidth() <= 0.f) return;
    const auto hit = Interactive("##featureSearch", box);
    auto* dl = ImGui::GetWindowDrawList();
    draw::Rect(dl, box, hit.hovered ? c.surfaceHover : split ? c.surface : c.surfaceInset, m.radiusSm);
    draw::RectOutline(dl, box, hit.hovered ? c.borderStrong : split ? c.borderSubtle : c.border, m.radiusSm);
    ImRect text = Inset(box, m.md, 0.f);
    icons::DrawCentered(dl, icons::Icon::Search, TakeLeft(text, m.iconMd).GetCenter(),
                        m.iconMd, c.textSecondary);
    text.Min.x += m.sm;
    draw::TextIn(dl, type::Role::Caption, TakeRight(text, 46.f * scale),
                 c.textTertiary, "Ctrl K", draw::Align::Right);
    draw::TextIn(dl, type::Role::Body, text, c.textSecondary, app::Tr("Search features"));

    constexpr auto popup = "##globalSearch";
    if (hit.pressed || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K, false) &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))) {
        featureQuery_.clear();
        featureSelection_ = 0;
        ImGui::OpenPopup(popup);
    }
    if (!ImGui::IsPopupOpen(popup)) return;

    const float panelW = std::min(480.f * scale, bar.GetWidth() - 2 * m.md);
    const float panelH = std::min(ImGui::GetMainViewport()->Size.y - bar.GetHeight() - m.md,
                                  SearchFieldHeight() + 8 * m.navItemHeight + 3 * m.md);
    const float panelX = split ? std::max(bar.Min.x + m.md, box.Max.x - panelW) : bar.GetCenter().x - panelW / 2;
    ImGui::SetNextWindowPos(ImVec2(panelX, split ? box.Min.y : bar.Max.y));
    ImGui::SetNextWindowSize(ImVec2(panelW, panelH));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, c.surfaceRaised);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, split ? m.radiusMd : m.radiusSm);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(m.md, m.md));
    if (ImGui::BeginPopup(popup, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar)) {
        const auto origin = ImGui::GetCursorScreenPos();
        ImRect area(origin.x, origin.y, origin.x + panelW - 2 * m.md, origin.y + panelH - 2 * m.md);
        const bool opening = ImGui::IsWindowAppearing();
        if (opening) ImGui::SetKeyboardFocusHere();
        SearchFieldOptions options;
        options.placeholder = "Search features";
        options.bare = split;
        const bool edited = SearchField("##query", TakeTop(area, SearchFieldHeight()), featureQuery_, options);
        const auto results = FindFeatures(featureQuery_);
        const int count = static_cast<int>(results.size());
        const int move = int(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) -
                         int(ImGui::IsKeyPressed(ImGuiKey_UpArrow));
        if (edited) featureSelection_ = 0;
        featureSelection_ = std::clamp(featureSelection_ + move, 0, std::max(0, count - 1));
        int chosen = !opening && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                                  ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) ? featureSelection_ : -1;

        if (split)
            draw::HDivider(ImGui::GetWindowDrawList(), area.Min.x - m.md, area.Max.x + m.md, area.Min.y + m.xs, c.borderSubtle);
        SkipTop(area, split ? m.md + m.xs : m.md);
        ImGui::SetCursorScreenPos(area.Min);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, split ? m.sm : ImGui::GetStyle().ScrollbarSize);
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, split ? IM_COL32(0, 0, 0, 0) : ImGui::GetColorU32(ImGuiCol_ScrollbarBg));
        if (ImGui::BeginChild("##matches", area.GetSize())) {
            auto* list = ImGui::GetWindowDrawList();
            if (!count) draw::TextIn(list, type::Role::Body, area, c.textSecondary,
                                     app::Tr("No matching features"), draw::Align::Center);
            for (int i = 0; i < count; ++i) {
                const auto& item = results[i];
                const auto pos = ImGui::GetCursorScreenPos();
                ImRect row(pos.x, pos.y, pos.x + ImGui::GetContentRegionAvail().x - (split ? m.xs : 0.f), pos.y + m.navItemHeight);
                ImGui::PushID(i);
                const auto action = Interactive("##result", row);
                ImGui::PopID();
                if (action.pressed) chosen = i;
                if ((opening || edited || move) && i == featureSelection_)
                    ImGui::SetScrollFromPosY(row.GetCenter().y - ImGui::GetWindowPos().y);
                if (action.visible) {
                    const bool selected = i == featureSelection_;
                    if (selected || action.hovered)
                        draw::Rect(list, row, selected ? c.navSelected : c.navHover, m.radiusSm);
                    ImRect inner = Inset(row, m.md, 0.f);
                    icons::DrawCentered(list, NavIcon(NavEntryFor(item.page)), TakeLeft(inner, m.iconMd).GetCenter(),
                                        m.iconMd, selected ? c.accent : c.textSecondary);
                    inner.Min.x += m.md;
                    if (item.section >= 0 || std::string_view(item.label) != app::PageTitle(item.page))
                        draw::TextIn(list, type::Role::Caption, TakeRight(inner, 123.f * scale),
                                     c.textSecondary, app::PageTitle(item.page), draw::Align::Right);
                    draw::TextIn(list, type::Role::Body, inner, c.textPrimary, item.label);
                }
                ImGui::ItemSize(row);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        } else if (chosen >= 0 && chosen < count) {
            context_.state->Navigate(results[chosen].page);
            context_.requestedSection = results[chosen].section;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void Shell::DrawPage(const ImRect& bounds) {
    app::AppState& state = *context_.state;

    const size_t index = static_cast<size_t>(state.page);
    IPage* page = index < pages_.size() ? pages_[index].get() : nullptr;
    if (page != nullptr) {
        page->Draw(bounds, context_);
        context_.requestedSection = -1;
    }
}

}  // namespace rs::ui
