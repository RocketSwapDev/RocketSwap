#include "backend/LocalWallet.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

namespace {

using namespace rs::backend;

void TestPricingAndEligibility() {
    Item body{"octane", 23, "Octane", ItemCategory::Body, Rarity::Import, "", true, false, 0, ""};
    Item bm{"interstellar", 5000, "Interstellar", ItemCategory::Decal, Rarity::BlackMarket, "", true, false, 0, ""};
    Item title{"gc", 100, "Grand Champion", ItemCategory::PlayerTitle, Rarity::Limited, "", false, false, 0, ""};
    Paint none{"none", "Unpainted", 0, true, 0, false};
    Paint tw{"tw", "Titanium White", 0xFFFFFF, false, 12, false};

    assert(IsShopEligibleItem(body));
    assert(IsShopEligibleItem(bm));
    assert(!IsShopEligibleItem(title));
    assert(CreditPriceForItem(body, nullptr) == 600);
    assert(CreditPriceForItem(body, &none) == 600);
    assert(CreditPriceForItem(body, &tw) == 700);
    assert(CreditPriceForItem(bm, &tw) == 2100);
}

void TestWalletLifecycleAndPendingRewards() {
    const auto dir = std::filesystem::temp_directory_path() / L"rocketswap-local-wallet-test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    const auto walletFile = dir / L"local-wallet.json";
    const auto pendingFile = dir / L"wallet-pending-rewards.tsv";

    {
        LocalWallet wallet(walletFile);
        assert(wallet.Credits() == LocalWallet::kStartingCredits);
        assert(wallet.TournamentTokens() == LocalWallet::kStartingTokens);

        assert(wallet.CanClaimDaily("2026-12-23"));
        assert(wallet.ClaimDaily("2026-12-23", "2026-12-23 12:00"));
        assert(!wallet.CanClaimDaily("2026-12-23"));
        assert(!wallet.ClaimDaily("2026-12-23", "2026-12-23 12:05"));
        assert(wallet.Credits() == LocalWallet::kStartingCredits + LocalWallet::kDailyCredits);
        assert(wallet.TournamentTokens() == LocalWallet::kStartingTokens + LocalWallet::kDailyTokens);

        assert(!wallet.RecordCreditPurchase(999999, "Too expensive"));
        assert(wallet.RecordCreditPurchase(500, "Fennec", "2026-12-23 12:10"));
        assert(wallet.Credits() == 1000);
        assert(wallet.TotalItemsClaimed() == 1);

        assert(!wallet.RecordCupRedemption(999999, "Too expensive cup"));
        assert(wallet.RecordCupRedemption(1200, "Prospects Cup: Octane", "2026-12-23 12:12"));
        assert(wallet.TournamentTokens() == 2300);
        assert(wallet.TotalItemsClaimed() == 2);

        {
            std::ofstream out(pendingFile, std::ios::binary | std::ios::trunc);
            out << "135\t750\t2v2\twin\t3 - 1\t2026-12-23 12:20\n";
            out << "65\t250\t2v2\tloss\t1 - 2\t2026-12-23 12:30\n";
        }
        const auto summary = wallet.ConsumePendingRewards(pendingFile);
        assert(summary.matchesProcessed == 2);
        assert(summary.creditsEarned == 200);
        assert(summary.tokensEarned == 1000);
        assert(wallet.Credits() == 1200);
        assert(wallet.TournamentTokens() == 3300);
        assert(wallet.MatchesRewarded() == 2);
        assert(!std::filesystem::exists(pendingFile, ec));

        assert(wallet.Save());
    }

    {
        LocalWallet reloaded(walletFile);
        assert(reloaded.Load());
        assert(reloaded.Credits() == 1200);
        assert(reloaded.TournamentTokens() == 3300);
        assert(reloaded.MatchesRewarded() == 2);
        assert(reloaded.TotalItemsClaimed() == 2);
        assert(reloaded.LastDailyClaimDate() == "2026-12-23");
        assert(reloaded.History().size() == 5);
    }

    std::filesystem::remove_all(dir, ec);
}

void TestCupRollingAndChromaticGuaranteedPaint() {
    std::vector<Item> catalog = {
        {"item_vr", 101, "Anodized", ItemCategory::PaintFinish, Rarity::VeryRare, "", false, false, 0, ""},
        {"item_imp", 102, "Fennec", ItemCategory::Body, Rarity::Import, "", true, false, 0, ""},
        {"item_exo", 103, "Zomba", ItemCategory::Wheels, Rarity::Exotic, "", true, false, 0, ""},
        {"item_bm", 104, "Mainframe", ItemCategory::Decal, Rarity::BlackMarket, "", true, false, 0, ""},
    };
    std::vector<Paint> paints = {
        {"none", "Unpainted", 0, true, 0, false},
        {"tw", "Titanium White", 0xFFFFFF, false, 12, false},
        {"blk", "Black", 0x111111, false, 1, false},
    };
    std::mt19937 rng(42);
    for (int i = 0; i < 40; ++i) {
        const auto roll = RollTournamentCup(TournamentCupTier::Chromatic, catalog, paints, rng);
        assert(roll.ok);
        assert(roll.item != nullptr);
        assert(roll.item->paintable);
        assert(roll.paint != nullptr && !roll.paint->none);
    }
}

}  // namespace

int main() {
    TestPricingAndEligibility();
    TestWalletLifecycleAndPendingRewards();
    TestCupRollingAndChromaticGuaranteedPaint();
    std::cout << "PASS: pricing, wallet persistence, daily claim, pending match rewards, and cup rolling.\n";
    return 0;
}
