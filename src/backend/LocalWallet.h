#pragma once

#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "backend/Types.h"

namespace rs::backend {

enum class TournamentCupTier {
    Prospects = 0,
    Challengers = 1,
    AllStars = 2,
    Chromatic = 3,
    COUNT_
};

struct TournamentCupSpec {
    TournamentCupTier tier = TournamentCupTier::Prospects;
    const char* name = "";
    const char* subtitle = "";
    int tokenCost = 0;
    int paintChancePercent = 0;  // 0..100
};

struct WalletEntry {
    std::string timestamp;
    std::string kind;         // "Purchase", "Cup", "Match", "Daily", "Reset"
    std::string description;
    int creditsDelta = 0;
    int tokensDelta = 0;
};

struct CupRollResult {
    bool ok = false;
    const Item* item = nullptr;
    const Paint* paint = nullptr;
};

struct PendingRewardSummary {
    int matchesProcessed = 0;
    int creditsEarned = 0;
    int tokensEarned = 0;
};

const std::vector<TournamentCupSpec>& TournamentCups();
const TournamentCupSpec& CupSpec(TournamentCupTier tier);

int CreditPriceForRarity(Rarity rarity);
int CreditPriceForItem(const Item& item, const Paint* paint);

bool IsShopEligibleItem(const Item& item);

CupRollResult RollTournamentCup(TournamentCupTier tier,
                                const std::vector<Item>& catalog,
                                const std::vector<Paint>& paints,
                                std::mt19937& rng);

std::string CurrentLocalDateIso();
std::string CurrentLocalTimestamp();

class LocalWallet {
public:
    static constexpr int kStartingCredits = 1000;
    static constexpr int kStartingTokens = 2000;
    static constexpr int kDailyCredits = 500;
    static constexpr int kDailyTokens = 1500;
    static constexpr int kMaxHistory = 50;

    explicit LocalWallet(std::filesystem::path storagePath = {});

    bool Load();
    bool Save() const;

    int Credits() const { return credits_; }
    int TournamentTokens() const { return tournamentTokens_; }
    bool SyncCosmeticCredits() const { return syncCosmeticCredits_; }
    void SetSyncCosmeticCredits(bool enabled) { syncCosmeticCredits_ = enabled; }
    int MatchesRewarded() const { return matchesRewarded_; }
    int TotalItemsClaimed() const { return totalItemsClaimed_; }
    const std::string& LastDailyClaimDate() const { return lastDailyClaimDate_; }
    const std::vector<WalletEntry>& History() const { return history_; }

    bool CanClaimDaily(const std::string& todayIso) const;
    bool ClaimDaily(const std::string& todayIso, const std::string& timestamp = {});

    bool CanAffordCredits(int cost) const { return cost >= 0 && credits_ >= cost; }
    bool CanAffordTokens(int cost) const { return cost >= 0 && tournamentTokens_ >= cost; }

    bool RecordCreditPurchase(int cost, const std::string& description,
                              const std::string& timestamp = {});
    bool RecordCupRedemption(int tokenCost, const std::string& description,
                             const std::string& timestamp = {});

    PendingRewardSummary ConsumePendingRewards(const std::filesystem::path& pendingFile = {});

    void Reset();

    static std::filesystem::path DefaultStoragePath();
    static std::filesystem::path DefaultPendingRewardsPath();

private:
    void PushHistory(WalletEntry entry);

    std::filesystem::path storagePath_;
    int credits_ = kStartingCredits;
    int tournamentTokens_ = kStartingTokens;
    bool syncCosmeticCredits_ = true;
    int matchesRewarded_ = 0;
    int totalItemsClaimed_ = 0;
    std::string lastDailyClaimDate_;
    std::vector<WalletEntry> history_;
};

}  // namespace rs::backend
