#include "ui/pages/ShopPage.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <vector>

#include "ui/components/Button.h"
#include "ui/components/Dropdown.h"
#include "ui/components/PageHeader.h"
#include "ui/components/Pagination.h"
#include "ui/components/Panel.h"
#include "ui/components/SearchField.h"
#include "ui/components/Tabs.h"
#include "ui/components/Toast.h"
#include "ui/components/Toggle.h"
#include "ui/core/Draw.h"
#include "ui/core/Layout.h"
#include "ui/core/ScrollArea.h"
#include "ui/core/Widget.h"
#include "ui/theme/Theme.h"
#include "ui/theme/Typography.h"

namespace rs::ui {
namespace {

std::string LowerAscii(const std::string& text) {
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

std::string FormatNumber(int value) {
    const bool negative = value < 0;
    std::string digits = std::to_string(negative ? -static_cast<long long>(value)
                                                 : static_cast<long long>(value));
    std::string formatted;
    int count = 0;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        if (count > 0 && count % 3 == 0) formatted.push_back(',');
        formatted.push_back(*it);
        ++count;
    }
    if (negative) formatted.push_back('-');
    std::reverse(formatted.begin(), formatted.end());
    return formatted;
}

ImU32 PackRgb(unsigned int rgb, unsigned int alpha = 255) {
    const unsigned int r = (rgb >> 16) & 0xFFu;
    const unsigned int g = (rgb >> 8) & 0xFFu;
    const unsigned int b = rgb & 0xFFu;
    return IM_COL32(r, g, b, alpha);
}

struct CategoryFilter {
    const char* label;
    bool any;
    backend::ItemCategory category;
};

const std::vector<CategoryFilter>& ShopCategories() {
    static const std::vector<CategoryFilter> filters = {
        {"All categories", true, backend::ItemCategory::Body},
        {"Bodies", false, backend::ItemCategory::Body},
        {"Decals", false, backend::ItemCategory::Decal},
        {"Wheels", false, backend::ItemCategory::Wheels},
        {"Rocket Boosts", false, backend::ItemCategory::Boost},
        {"Goal Explosions", false, backend::ItemCategory::Explosion},
        {"Trails", false, backend::ItemCategory::Trail},
        {"Toppers", false, backend::ItemCategory::Topper},
        {"Antennas", false, backend::ItemCategory::Antenna},
        {"Banners", false, backend::ItemCategory::Banner},
        {"Avatar Borders", false, backend::ItemCategory::AvatarBorder},
        {"Paint Finishes", false, backend::ItemCategory::PaintFinish},
    };
    return filters;
}

}  // namespace

ShopPage::ShopPage() : rng_(std::random_device{}()) {}

void ShopPage::EnsureLoaded(PageContext& context) {
    const auto now = std::chrono::steady_clock::now();
    if (!loaded_) {
        loaded_ = true;
        if (!wallet_.Load()) {
            wallet_.Save();
        }
        const auto rewards = wallet_.ConsumePendingRewards();
        if (rewards.matchesProcessed > 0) {
            wallet_.Save();
            SyncCreditsIfEnabled(context);
            PushToast(ToastTone::Success, "Match rewards collected",
                      "+" + FormatNumber(rewards.creditsEarned) + " Credits, +" +
                          FormatNumber(rewards.tokensEarned) + " Tournament Tokens.");
        } else {
            SyncCreditsIfEnabled(context);
        }
        lastPoll_ = now;
        return;
    }

    if (now - lastPoll_ >= std::chrono::seconds(2)) {
        lastPoll_ = now;
        const auto rewards = wallet_.ConsumePendingRewards();
        if (rewards.matchesProcessed > 0) {
            wallet_.Save();
            SyncCreditsIfEnabled(context);
            PushToast(ToastTone::Success, "Match rewards collected",
                      "+" + FormatNumber(rewards.creditsEarned) + " Credits, +" +
                          FormatNumber(rewards.tokensEarned) + " Tournament Tokens.");
        }
    }
}

void ShopPage::SyncCreditsIfEnabled(PageContext& context) {
    if (wallet_.SyncCosmeticCredits() && context.services.loadouts) {
        context.services.loadouts->SetCosmeticCredits(wallet_.Credits());
    }
}

void ShopPage::Draw(const ImRect& content, PageContext& context) {
    EnsureLoaded(context);
    const auto& metrics = theme::M();
    const float scale = theme::Active().scale();

    ImGui::SetCursorScreenPos(content.Min);
    if (!BeginScrollArea("##shopPage", content.GetSize())) {
        EndScrollArea();
        return;
    }
    ImRect area = PageColumn(content.GetWidth(), std::round(980.0f * scale));
    const float width = area.GetWidth();

    PageHeader(TakeTop(area, PageHeaderHeight(app::PageDescription(app::PageId::Shop), width)),
               "Shop", app::PageDescription(app::PageId::Shop));

    DrawWalletBar(area, context);
    SkipTop(area, metrics.lg);

    const std::vector<TabItem> tabs = {
        {"Item Shop", -1},
        {"Tournament Cups", static_cast<int>(backend::TournamentCups().size())},
        {"History & Rewards", static_cast<int>(wallet_.History().size())},
    };
    Tabs("##shopTabs", TakeTop(area, TabsHeight()), tabs, tab_);
    SkipTop(area, metrics.lg);

    if (tab_ == 0) {
        DrawItemShopTab(area, context);
    } else if (tab_ == 1) {
        DrawCupsTab(area, context);
    } else {
        DrawHistoryTab(area, context);
    }

    SkipTop(area, metrics.xl);
    EndScrollArea();
}

void ShopPage::DrawWalletBar(ImRect& area, PageContext& context) {
    const auto& colors = theme::C();
    const auto& metrics = theme::M();
    const float scale = theme::Active().scale();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    ImRect bar = TakeTop(area, std::round(96.0f * scale));
    Surface(bar);
    ImRect inner = Inset(bar, metrics.xl, metrics.md);

    const std::string today = backend::CurrentLocalDateIso();
    const bool canClaim = wallet_.CanClaimDaily(today);
    ButtonOptions claimOpts;
    claimOpts.variant = canClaim ? ButtonVariant::Primary : ButtonVariant::Secondary;
    claimOpts.leadingIcon = icons::Icon::Sparkle;
    claimOpts.disabled = !canClaim;
    const char* claimLabel = canClaim ? "Claim daily (+500 / +1,500)" : "Daily claimed";
    const float claimWidth = ButtonWidth(claimLabel, claimOpts);
    ImRect claimBox = TakeRight(inner, claimWidth);
    if (Button("##shopClaimDaily", CenterIn(claimBox, ImVec2(claimWidth, ButtonHeight(claimOpts.size))),
               claimLabel, claimOpts)) {
        if (wallet_.ClaimDaily(today)) {
            wallet_.Save();
            SyncCreditsIfEnabled(context);
            PushToast(ToastTone::Success, "Daily reward claimed",
                      "+500 Credits and +1,500 Tournament Tokens added.");
        }
    }
    inner.Max.x -= metrics.xl;

    ToggleOptions toggleOpts;
    toggleOpts.compact = true;
    const float syncBlockW = std::round(190.0f * scale);
    ImRect syncBox = TakeRight(inner, syncBlockW);
    bool syncEnabled = wallet_.SyncCosmeticCredits();
    ImRect syncToggleRect = CenterIn(TakeRight(syncBox, ToggleSize(toggleOpts).x), ToggleSize(toggleOpts));
    if (Toggle("##shopSyncCredits", syncToggleRect, syncEnabled, toggleOpts)) {
        wallet_.SetSyncCosmeticCredits(syncEnabled);
        wallet_.Save();
        SyncCreditsIfEnabled(context);
    }
    draw::TextIn(drawList, type::Role::Caption,
                 ImRect(syncBox.Min, ImVec2(syncBox.Max.x - metrics.sm, syncBox.Max.y)),
                 colors.textSecondary, "Sync Credits to game", draw::Align::Right);
    inner.Max.x -= metrics.xl;

    const float colW = inner.GetWidth() * 0.5f;
    ImRect creditsCol(inner.Min, ImVec2(inner.Min.x + colW, inner.Max.y));
    ImRect tokensCol(ImVec2(inner.Min.x + colW, inner.Min.y), inner.Max);

    draw::Text(drawList, type::Role::Caption, creditsCol.Min, colors.textSecondary, "LOCAL CREDITS");
    const std::string creditsStr = FormatNumber(wallet_.Credits()) + " Credits";
    draw::Text(drawList, type::Role::PageTitle,
               ImVec2(creditsCol.Min.x, creditsCol.Min.y + type::LineHeight(type::Role::Caption) + metrics.xs),
               colors.textPrimary, creditsStr.c_str());

    draw::Text(drawList, type::Role::Caption, tokensCol.Min, colors.textSecondary, "TOURNAMENT TOKENS");
    const std::string tokensStr = FormatNumber(wallet_.TournamentTokens()) + " Tokens";
    draw::Text(drawList, type::Role::PageTitle,
               ImVec2(tokensCol.Min.x, tokensCol.Min.y + type::LineHeight(type::Role::Caption) + metrics.xs),
               colors.textPrimary, tokensStr.c_str());
}

void ShopPage::DrawItemShopTab(ImRect& area, PageContext& context) {
    const auto& colors = theme::C();
    const auto& metrics = theme::M();
    const float scale = theme::Active().scale();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    if (!context.services.items || !context.services.loadouts) {
        ImRect empty = TakeTop(area, std::round(100.0f * scale));
        Surface(empty, SurfaceLevel::Inset);
        draw::TextIn(drawList, type::Role::Secondary, empty, colors.textSecondary,
                     "Item catalog is unavailable.", draw::Align::Center);
        return;
    }

    const auto& allItems = context.services.items->All();
    const auto& spawnPaints = context.services.items->SpawnPaints();

    std::vector<std::string> catLabels;
    catLabels.reserve(ShopCategories().size());
    for (const auto& f : ShopCategories()) catLabels.emplace_back(f.label);

    std::vector<std::string> paintLabels;
    std::vector<unsigned int> paintSwatches;
    paintLabels.reserve(spawnPaints.size());
    paintSwatches.reserve(spawnPaints.size());
    for (const auto& p : spawnPaints) {
        paintLabels.push_back(p.name);
        paintSwatches.push_back(p.none ? 0x666B7Au : p.rgb);
    }
    if (paintIndex_ < 0 || paintIndex_ >= static_cast<int>(spawnPaints.size())) paintIndex_ = 0;

    ImRect filterRow = TakeTop(area, SearchFieldHeight());
    const float dropW = std::round(190.0f * scale);
    ImRect paintBox = TakeRight(filterRow, dropW);
    filterRow.Max.x -= metrics.md;
    ImRect catBox = TakeRight(filterRow, dropW);
    filterRow.Max.x -= metrics.md;

    TextFieldOptions searchOpts;
    searchOpts.placeholder = "Search items to buy and spawn...";
    if (TextField("##shopSearch", filterRow, search_, searchOpts)) page_ = 0;

    DropdownOptions catOpts;
    catOpts.placeholder = "Category";
    if (Dropdown("##shopCategory", catBox, catLabels, categoryIndex_, catOpts)) page_ = 0;

    DropdownOptions paintOpts;
    paintOpts.placeholder = "Paint";
    paintOpts.swatches = &paintSwatches;
    Dropdown("##shopPaint", paintBox, paintLabels, paintIndex_, paintOpts);

    SkipTop(area, metrics.md);

    const std::string needle = LowerAscii(search_);
    const CategoryFilter& activeCat = ShopCategories()[static_cast<size_t>(
        std::clamp(categoryIndex_, 0, static_cast<int>(ShopCategories().size()) - 1))];

    std::vector<const backend::Item*> filtered;
    filtered.reserve(allItems.size());
    for (const backend::Item& item : allItems) {
        if (!backend::IsShopEligibleItem(item)) continue;
        if (!activeCat.any && item.category != activeCat.category) continue;
        if (!needle.empty() && LowerAscii(item.name).find(needle) == std::string::npos) continue;
        filtered.push_back(&item);
    }

    constexpr int kPageSize = 12;
    const int totalItems = static_cast<int>(filtered.size());
    const int totalPages = std::max(1, (totalItems + kPageSize - 1) / kPageSize);
    page_ = std::clamp(page_, 0, totalPages - 1);

    if (filtered.empty()) {
        ImRect empty = TakeTop(area, std::round(100.0f * scale));
        Surface(empty, SurfaceLevel::Inset);
        draw::TextIn(drawList, type::Role::Secondary, empty, colors.textSecondary,
                     "No items match your search.", draw::Align::Center);
        return;
    }

    const backend::Paint* selectedPaint =
        (!spawnPaints.empty() && paintIndex_ >= 0 && paintIndex_ < static_cast<int>(spawnPaints.size()))
            ? &spawnPaints[static_cast<size_t>(paintIndex_)]
            : nullptr;

    const int beginIdx = page_ * kPageSize;
    const int endIdx = std::min(totalItems, beginIdx + kPageSize);
    for (int i = beginIdx; i < endIdx; ++i) {
        const backend::Item& item = *filtered[static_cast<size_t>(i)];
        const backend::Paint* appliedPaint =
            (item.paintable && selectedPaint != nullptr && !selectedPaint->none) ? selectedPaint : nullptr;
        const int price = backend::CreditPriceForItem(item, appliedPaint);
        const bool canAfford = wallet_.CanAffordCredits(price);

        ImRect row = TakeTop(area, std::round(66.0f * scale));
        Surface(row);
        ImRect inner = Inset(row, metrics.lg, metrics.sm);

        const std::string buyLabel = "Buy (" + FormatNumber(price) + " Cr)";
        ButtonOptions buyOpts;
        buyOpts.variant = canAfford ? ButtonVariant::Primary : ButtonVariant::Secondary;
        buyOpts.size = ButtonSize::Small;
        buyOpts.disabled = !canAfford;
        const float buyW = std::max(std::round(138.0f * scale), ButtonWidth(buyLabel.c_str(), buyOpts));
        ImRect buyBox = TakeRight(inner, buyW);
        if (Button(("##shopBuy" + std::to_string(item.productId) + "_" + std::to_string(i)).c_str(),
                   CenterIn(buyBox, ImVec2(buyW, ButtonHeight(buyOpts.size))),
                   buyLabel.c_str(), buyOpts)) {
            if (context.services.loadouts->SpawnLocal(item, appliedPaint)) {
                std::string label = item.name;
                if (appliedPaint != nullptr) label += " (" + appliedPaint->name + ")";
                wallet_.RecordCreditPurchase(price, label);
                wallet_.Save();
                SyncCreditsIfEnabled(context);
                PushToast(ToastTone::Success, "Purchased and spawned",
                          label + " added to your RocketSwap inventory.");
            } else {
                const std::string err = context.services.loadouts->LastError();
                PushToast(ToastTone::Error, "Purchase failed",
                          err.empty() ? "Could not spawn item. Credits were not spent." : err);
            }
        }

        inner.Max.x -= metrics.lg;
        const float dotR = std::round(4.0f * scale);
        const float titleY = inner.Min.y + std::round(4.0f * scale);
        drawList->AddCircleFilled(ImVec2(inner.Min.x + dotR, titleY + type::LineHeight(type::Role::BodyStrong) * 0.5f),
                                  dotR, PackRgb(backend::RarityColor(item.rarity)));
        const float textX = inner.Min.x + dotR * 2.0f + metrics.sm;
        std::string displayTitle = item.name;
        if (appliedPaint != nullptr) displayTitle += "  [" + appliedPaint->name + "]";
        draw::Text(drawList, type::Role::BodyStrong, ImVec2(textX, titleY), colors.textPrimary,
                   displayTitle.c_str());

        std::string meta = std::string(backend::CategoryLabel(item.category)) + "  |  " +
                           backend::RarityLabel(item.rarity);
        if (!item.paintable && selectedPaint != nullptr && !selectedPaint->none) {
            meta += "  |  Unpaintable";
        }
        draw::Text(drawList, type::Role::Caption,
                   ImVec2(textX, titleY + type::LineHeight(type::Role::BodyStrong) + metrics.xs * 0.5f),
                   colors.textSecondary, meta.c_str());

        SkipTop(area, metrics.sm);
    }

    SkipTop(area, metrics.sm);
    Pagination("##shopPaging", TakeTop(area, PaginationHeight()), page_, kPageSize, totalItems, "items");
}

void ShopPage::DrawCupsTab(ImRect& area, PageContext& context) {
    const auto& colors = theme::C();
    const auto& metrics = theme::M();
    const float scale = theme::Active().scale();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    if (!lastDropTitle_.empty()) {
        ImRect banner = TakeTop(area, std::round(74.0f * scale));
        Surface(banner, SurfaceLevel::Inset);
        ImRect inner = Inset(banner, metrics.xl, metrics.md);
        const float dotR = std::round(5.0f * scale);
        drawList->AddCircleFilled(ImVec2(inner.Min.x + dotR, inner.Min.y + type::LineHeight(type::Role::BodyStrong) * 0.5f),
                                  dotR, PackRgb(lastDropColor_));
        const float tx = inner.Min.x + dotR * 2.0f + metrics.sm;
        draw::Text(drawList, type::Role::BodyStrong, ImVec2(tx, inner.Min.y), colors.textPrimary,
                   lastDropTitle_.c_str());
        draw::Text(drawList, type::Role::Caption,
                   ImVec2(tx, inner.Min.y + type::LineHeight(type::Role::BodyStrong) + metrics.xs),
                   colors.textSecondary, lastDropSubtitle_.c_str());
        SkipTop(area, metrics.md);
    }

    for (const auto& cup : backend::TournamentCups()) {
        const bool canAfford = wallet_.CanAffordTokens(cup.tokenCost);
        ImRect card = TakeTop(area, std::round(84.0f * scale));
        Surface(card);
        ImRect inner = Inset(card, metrics.xl, metrics.md);

        const std::string btnLabel = "Open (" + FormatNumber(cup.tokenCost) + " Tokens)";
        ButtonOptions openOpts;
        openOpts.variant = canAfford ? ButtonVariant::Primary : ButtonVariant::Secondary;
        openOpts.leadingIcon = icons::Icon::Trophy;
        openOpts.disabled = !canAfford || !context.services.items || !context.services.loadouts;
        const float btnW = std::max(std::round(190.0f * scale), ButtonWidth(btnLabel.c_str(), openOpts));
        ImRect btnBox = TakeRight(inner, btnW);

        if (Button(("##openCup" + std::to_string(static_cast<int>(cup.tier))).c_str(),
                   CenterIn(btnBox, ImVec2(btnW, ButtonHeight(openOpts.size))),
                   btnLabel.c_str(), openOpts)) {
            const auto roll = backend::RollTournamentCup(
                cup.tier, context.services.items->All(), context.services.items->SpawnPaints(), rng_);
            if (!roll.ok || roll.item == nullptr) {
                PushToast(ToastTone::Error, "Cup unavailable", "No eligible items in catalog.");
            } else if (context.services.loadouts->SpawnLocal(*roll.item, roll.paint)) {
                std::string label = roll.item->name;
                if (roll.paint != nullptr) label += " (" + roll.paint->name + ")";
                wallet_.RecordCupRedemption(cup.tokenCost, std::string(cup.name) + ": " + label);
                wallet_.Save();
                lastDropTitle_ = "Last drop: " + label;
                lastDropSubtitle_ = std::string(cup.name) + "  |  " +
                                    backend::RarityLabel(roll.item->rarity) + " " +
                                    backend::CategoryLabel(roll.item->category) +
                                    " — spawned into your inventory";
                lastDropColor_ = backend::RarityColor(roll.item->rarity);
                PushToast(ToastTone::Success, cup.name, "Unlocked and spawned: " + label);
            } else {
                const std::string err = context.services.loadouts->LastError();
                PushToast(ToastTone::Error, "Cup spawn failed",
                          err.empty() ? "Could not spawn rolled item. Tokens were not spent." : err);
            }
        }

        inner.Max.x -= metrics.lg;
        draw::Text(drawList, type::Role::BodyStrong, inner.Min, colors.textPrimary, cup.name);
        draw::Text(drawList, type::Role::Caption,
                   ImVec2(inner.Min.x, inner.Min.y + type::LineHeight(type::Role::BodyStrong) + metrics.xs),
                   colors.textSecondary, cup.subtitle);

        SkipTop(area, metrics.md);
    }
}

void ShopPage::DrawHistoryTab(ImRect& area, PageContext& context) {
    const auto& colors = theme::C();
    const auto& metrics = theme::M();
    const float scale = theme::Active().scale();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    ImRect info = TakeTop(area, std::round(112.0f * scale));
    Surface(info);
    ImRect inner = Inset(info, metrics.xl, metrics.md);

    ButtonOptions resetOpts;
    resetOpts.variant = ButtonVariant::Danger;
    resetOpts.size = ButtonSize::Small;
    const float resetW = ButtonWidth("Reset wallet", resetOpts);
    ImRect resetBox = TakeRight(inner, resetW);
    if (Button("##shopResetWallet", CenterIn(resetBox, ImVec2(resetW, ButtonHeight(resetOpts.size))),
               "Reset wallet", resetOpts)) {
        wallet_.Reset();
        wallet_.Save();
        SyncCreditsIfEnabled(context);
        lastDropTitle_.clear();
        PushToast(ToastTone::Info, "Wallet reset", "Balances restored to starting amounts.");
    }

    inner.Max.x -= metrics.lg;
    draw::Text(drawList, type::Role::BodyStrong, inner.Min, colors.textPrimary,
               "How to earn local currency");
    const float y1 = inner.Min.y + type::LineHeight(type::Role::BodyStrong) + metrics.xs;
    draw::Text(drawList, type::Role::Caption, ImVec2(inner.Min.x, y1), colors.textSecondary,
               "Matches (via Tracker): +50 Cr & +250 Tokens per match, +50 Cr & +500 Tokens per win, +10/goal, +5/assist, +5/save.");
    const float y2 = y1 + type::LineHeight(type::Role::Caption) + metrics.xs;
    const std::string stats = "Matches rewarded: " + std::to_string(wallet_.MatchesRewarded()) +
                              "  |  Items claimed: " + std::to_string(wallet_.TotalItemsClaimed()) +
                              "  |  Daily claim: +500 Cr & +1,500 Tokens once per day.";
    draw::Text(drawList, type::Role::Caption, ImVec2(inner.Min.x, y2), colors.textSecondary, stats.c_str());

    SkipTop(area, metrics.lg);

    const auto& history = wallet_.History();
    if (history.empty()) {
        ImRect empty = TakeTop(area, std::round(96.0f * scale));
        Surface(empty, SurfaceLevel::Inset);
        draw::TextIn(drawList, type::Role::Secondary, empty, colors.textSecondary,
                     "No wallet activity yet.", draw::Align::Center);
        return;
    }

    for (const auto& entry : history) {
        ImRect row = TakeTop(area, std::round(58.0f * scale));
        Surface(row);
        ImRect rowInner = Inset(row, metrics.lg, metrics.sm);

        std::string delta;
        if (entry.creditsDelta != 0) {
            delta += (entry.creditsDelta > 0 ? "+" : "") + FormatNumber(entry.creditsDelta) + " Cr";
        }
        if (entry.tokensDelta != 0) {
            if (!delta.empty()) delta += "  |  ";
            delta += (entry.tokensDelta > 0 ? "+" : "") + FormatNumber(entry.tokensDelta) + " Tokens";
        }
        const float deltaW = std::round(210.0f * scale);
        ImRect deltaBox = TakeRight(rowInner, deltaW);
        draw::TextIn(drawList, type::Role::BodyStrong, deltaBox,
                     (entry.creditsDelta > 0 || entry.tokensDelta > 0) ? colors.success : colors.textPrimary,
                     delta.c_str(), draw::Align::Right);

        const std::string title = entry.kind + "  —  " + entry.description;
        draw::Text(drawList, type::Role::BodyStrong, rowInner.Min, colors.textPrimary, title.c_str());
        draw::Text(drawList, type::Role::Caption,
                   ImVec2(rowInner.Min.x, rowInner.Min.y + type::LineHeight(type::Role::BodyStrong) + metrics.xs * 0.5f),
                   colors.textSecondary, entry.timestamp.c_str());
        SkipTop(area, metrics.xs);
    }
}

}  // namespace rs::ui
