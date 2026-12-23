#pragma once

#include <chrono>
#include <random>
#include <string>

#include "backend/LocalWallet.h"
#include "ui/pages/Page.h"

namespace rs::ui {

class ShopPage final : public IPage {
public:
    ShopPage();
    void Draw(const ImRect& content, PageContext& context) override;

private:
    void EnsureLoaded(PageContext& context);
    void SyncCreditsIfEnabled(PageContext& context);
    void DrawWalletBar(ImRect& area, PageContext& context);
    void DrawItemShopTab(ImRect& area, PageContext& context);
    void DrawCupsTab(ImRect& area, PageContext& context);
    void DrawHistoryTab(ImRect& area, PageContext& context);

    backend::LocalWallet wallet_;
    bool loaded_ = false;
    std::chrono::steady_clock::time_point lastPoll_{};
    std::mt19937 rng_;

    int tab_ = 0;
    std::string search_;
    int categoryIndex_ = 0;
    int paintIndex_ = 0;
    int page_ = 0;

    std::string lastDropTitle_;
    std::string lastDropSubtitle_;
    unsigned int lastDropColor_ = 0;
};

}  // namespace rs::ui
