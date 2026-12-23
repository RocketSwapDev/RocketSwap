#include "backend/LocalWallet.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

#include <nlohmann/json.hpp>
#include <windows.h>

namespace rs::backend {
namespace {

std::filesystem::path LocalDataRoot() {
    wchar_t path[32768]{};
    const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", path,
                                                 static_cast<DWORD>(std::size(path)));
    if (count == 0 || count >= std::size(path)) return {};
    return std::filesystem::path(path) / L"RocketSwapRS";
}

Rarity RollRarityForCup(TournamentCupTier tier, std::mt19937& rng) {
    std::uniform_int_distribution<int> dist(0, 99);
    const int roll = dist(rng);
    switch (tier) {
        case TournamentCupTier::Prospects:
            if (roll < 65) return Rarity::Uncommon;
            if (roll < 90) return Rarity::Rare;
            if (roll < 98) return Rarity::VeryRare;
            return Rarity::Import;
        case TournamentCupTier::Challengers:
            if (roll < 50) return Rarity::Rare;
            if (roll < 82) return Rarity::VeryRare;
            if (roll < 95) return Rarity::Import;
            if (roll < 99) return Rarity::Exotic;
            return Rarity::BlackMarket;
        case TournamentCupTier::AllStars:
            if (roll < 45) return Rarity::VeryRare;
            if (roll < 80) return Rarity::Import;
            if (roll < 95) return Rarity::Exotic;
            return Rarity::BlackMarket;
        case TournamentCupTier::Chromatic:
            if (roll < 30) return Rarity::VeryRare;
            if (roll < 65) return Rarity::Import;
            if (roll < 90) return Rarity::Exotic;
            return Rarity::BlackMarket;
        default:
            return Rarity::Rare;
    }
}

}  // namespace

const std::vector<TournamentCupSpec>& TournamentCups() {
    static const std::vector<TournamentCupSpec> cups = {
        {TournamentCupTier::Prospects, "Prospects Cup",
         "65% Uncommon, 25% Rare, 8% Very Rare, 2% Import (20% painted)", 1200, 20},
        {TournamentCupTier::Challengers, "Challengers Cup",
         "50% Rare, 32% Very Rare, 13% Import, 4% Exotic, 1% Black Market (30% painted)", 4000, 30},
        {TournamentCupTier::AllStars, "All-Stars Cup",
         "45% Very Rare, 35% Import, 15% Exotic, 5% Black Market (40% painted)", 12000, 40},
        {TournamentCupTier::Chromatic, "Chromatic Cup",
         "30% Very Rare, 35% Import, 25% Exotic, 10% Black Market (100% painted)", 20000, 100},
    };
    return cups;
}

const TournamentCupSpec& CupSpec(TournamentCupTier tier) {
    const auto& cups = TournamentCups();
    const size_t idx = static_cast<size_t>(tier);
    return idx < cups.size() ? cups[idx] : cups.front();
}

int CreditPriceForRarity(Rarity rarity) {
    switch (rarity) {
        case Rarity::Common: return 50;
        case Rarity::Uncommon: return 100;
        case Rarity::Rare: return 200;
        case Rarity::VeryRare: return 400;
        case Rarity::Import: return 600;
        case Rarity::Exotic: return 800;
        case Rarity::BlackMarket: return 2000;
        case Rarity::Limited: return 500;
        default: return 200;
    }
}

int CreditPriceForItem(const Item& item, const Paint* paint) {
    int price = CreditPriceForRarity(item.rarity);
    if (paint != nullptr && !paint->none) {
        price += 100;
    }
    return price;
}

bool IsShopEligibleItem(const Item& item) {
    if (item.productId <= 0 || item.name.empty()) return false;
    switch (item.category) {
        case ItemCategory::Crate:
        case ItemCategory::Blueprint:
        case ItemCategory::Currency:
        case ItemCategory::PlayerTitle:
        case ItemCategory::BoostAudio:
            return false;
        default:
            return true;
    }
}

CupRollResult RollTournamentCup(TournamentCupTier tier,
                                const std::vector<Item>& catalog,
                                const std::vector<Paint>& paints,
                                std::mt19937& rng) {
    CupRollResult result;
    const TournamentCupSpec& spec = CupSpec(tier);
    const Rarity targetRarity = RollRarityForCup(tier, rng);
    const bool requirePaintable = (spec.paintChancePercent >= 100);

    std::vector<const Item*> exactPool;
    std::vector<const Item*> fallbackPool;
    for (const Item& item : catalog) {
        if (!IsShopEligibleItem(item)) continue;
        if (requirePaintable && !item.paintable) continue;
        fallbackPool.push_back(&item);
        if (item.rarity == targetRarity) {
            exactPool.push_back(&item);
        }
    }
    if (fallbackPool.empty()) {
        for (const Item& item : catalog) {
            if (IsShopEligibleItem(item)) fallbackPool.push_back(&item);
        }
    }
    const auto& chosenPool = exactPool.empty() ? fallbackPool : exactPool;
    if (chosenPool.empty()) return result;

    std::uniform_int_distribution<size_t> itemDist(0, chosenPool.size() - 1);
    result.item = chosenPool[itemDist(rng)];
    result.ok = true;

    if (result.item->paintable && spec.paintChancePercent > 0) {
        std::vector<const Paint*> realPaints;
        for (const Paint& p : paints) {
            if (!p.none && !p.experimental) realPaints.push_back(&p);
        }
        if (!realPaints.empty()) {
            std::uniform_int_distribution<int> pctDist(0, 99);
            if (pctDist(rng) < spec.paintChancePercent) {
                std::uniform_int_distribution<size_t> paintDist(0, realPaints.size() - 1);
                result.paint = realPaints[paintDist(rng)];
            }
        }
    }
    return result;
}

std::string CurrentLocalDateIso() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    std::ostringstream oss;
    oss << std::put_time(&local, "%Y-%m-%d");
    return oss.str();
}

std::string CurrentLocalTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    std::ostringstream oss;
    oss << std::put_time(&local, "%Y-%m-%d %H:%M");
    return oss.str();
}

std::filesystem::path LocalWallet::DefaultStoragePath() {
    const auto root = LocalDataRoot();
    return root.empty() ? std::filesystem::path{} : root / L"local-wallet.json";
}

std::filesystem::path LocalWallet::DefaultPendingRewardsPath() {
    const auto root = LocalDataRoot();
    return root.empty() ? std::filesystem::path{} : root / L"wallet-pending-rewards.tsv";
}

LocalWallet::LocalWallet(std::filesystem::path storagePath)
    : storagePath_(storagePath.empty() ? DefaultStoragePath() : std::move(storagePath)) {}

bool LocalWallet::Load() {
    if (storagePath_.empty()) return false;
    try {
        std::ifstream input(storagePath_, std::ios::binary);
        if (!input) return false;
        const auto json = nlohmann::json::parse(input, nullptr, false);
        if (!json.is_object()) return false;
        credits_ = std::max(0, json.value("credits", kStartingCredits));
        tournamentTokens_ = std::max(0, json.value("tournamentTokens", kStartingTokens));
        syncCosmeticCredits_ = json.value("syncCosmeticCredits", true);
        matchesRewarded_ = std::max(0, json.value("matchesRewarded", 0));
        totalItemsClaimed_ = std::max(0, json.value("totalItemsClaimed", 0));
        lastDailyClaimDate_ = json.value("lastDailyClaimDate", std::string{});
        history_.clear();
        if (json.contains("history") && json["history"].is_array()) {
            for (const auto& entry : json["history"]) {
                if (!entry.is_object()) continue;
                WalletEntry item;
                item.timestamp = entry.value("timestamp", std::string{});
                item.kind = entry.value("kind", std::string{});
                item.description = entry.value("description", std::string{});
                item.creditsDelta = entry.value("creditsDelta", 0);
                item.tokensDelta = entry.value("tokensDelta", 0);
                history_.push_back(std::move(item));
                if (static_cast<int>(history_.size()) >= kMaxHistory) break;
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool LocalWallet::Save() const {
    if (storagePath_.empty()) return false;
    try {
        std::filesystem::create_directories(storagePath_.parent_path());
        nlohmann::json json;
        json["version"] = 1;
        json["credits"] = credits_;
        json["tournamentTokens"] = tournamentTokens_;
        json["syncCosmeticCredits"] = syncCosmeticCredits_;
        json["matchesRewarded"] = matchesRewarded_;
        json["totalItemsClaimed"] = totalItemsClaimed_;
        json["lastDailyClaimDate"] = lastDailyClaimDate_;
        json["history"] = nlohmann::json::array();
        for (const WalletEntry& entry : history_) {
            json["history"].push_back({
                {"timestamp", entry.timestamp},
                {"kind", entry.kind},
                {"description", entry.description},
                {"creditsDelta", entry.creditsDelta},
                {"tokensDelta", entry.tokensDelta},
            });
        }
        const auto temporary = std::filesystem::path(storagePath_.wstring() + L".tmp");
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output << json.dump(2) << '\n';
        output.close();
        if (!output) return false;
        return MoveFileExW(temporary.c_str(), storagePath_.c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    } catch (...) {
        return false;
    }
}

bool LocalWallet::CanClaimDaily(const std::string& todayIso) const {
    return !todayIso.empty() && lastDailyClaimDate_ != todayIso;
}

bool LocalWallet::ClaimDaily(const std::string& todayIso, const std::string& timestamp) {
    if (!CanClaimDaily(todayIso)) return false;
    credits_ += kDailyCredits;
    tournamentTokens_ += kDailyTokens;
    lastDailyClaimDate_ = todayIso;
    PushHistory({timestamp.empty() ? CurrentLocalTimestamp() : timestamp,
                 "Daily", "Daily reward claimed", kDailyCredits, kDailyTokens});
    return true;
}

bool LocalWallet::RecordCreditPurchase(int cost, const std::string& description,
                                       const std::string& timestamp) {
    if (!CanAffordCredits(cost)) return false;
    credits_ -= cost;
    ++totalItemsClaimed_;
    PushHistory({timestamp.empty() ? CurrentLocalTimestamp() : timestamp,
                 "Purchase", description, -cost, 0});
    return true;
}

bool LocalWallet::RecordCupRedemption(int tokenCost, const std::string& description,
                                      const std::string& timestamp) {
    if (!CanAffordTokens(tokenCost)) return false;
    tournamentTokens_ -= tokenCost;
    ++totalItemsClaimed_;
    PushHistory({timestamp.empty() ? CurrentLocalTimestamp() : timestamp,
                 "Cup", description, 0, -tokenCost});
    return true;
}

PendingRewardSummary LocalWallet::ConsumePendingRewards(const std::filesystem::path& pendingFile) {
    PendingRewardSummary summary;
    const auto source = pendingFile.empty() ? DefaultPendingRewardsPath() : pendingFile;
    if (source.empty()) return summary;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(source, ec)) return summary;

    const auto processing = std::filesystem::path(source.wstring() + L".processing");
    if (MoveFileExW(source.c_str(), processing.c_str(), MOVEFILE_REPLACE_EXISTING) == FALSE) {
        return summary;
    }

    try {
        std::ifstream input(processing, std::ios::binary);
        std::string line;
        while (std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            std::vector<std::string> fields;
            size_t start = 0;
            while (true) {
                const size_t tab = line.find('\t', start);
                fields.push_back(line.substr(start, tab == std::string::npos ? tab : tab - start));
                if (tab == std::string::npos) break;
                start = tab + 1;
            }
            if (fields.size() < 5) continue;
            int earnedCredits = 0;
            int earnedTokens = 0;
            try {
                earnedCredits = std::max(0, std::stoi(fields[0]));
                earnedTokens = std::max(0, std::stoi(fields[1]));
            } catch (...) {
                continue;
            }
            if (earnedCredits == 0 && earnedTokens == 0) continue;
            const std::string playlist = fields[2].empty() ? "Match" : fields[2];
            const std::string result = fields[3];
            const std::string score = fields[4];
            const std::string ts = fields.size() >= 6 && !fields[5].empty()
                                       ? fields[5]
                                       : CurrentLocalTimestamp();
            credits_ += earnedCredits;
            tournamentTokens_ += earnedTokens;
            ++matchesRewarded_;
            ++summary.matchesProcessed;
            summary.creditsEarned += earnedCredits;
            summary.tokensEarned += earnedTokens;
            std::string desc = playlist + " " + result;
            if (!score.empty()) desc += " (" + score + ")";
            PushHistory({ts, "Match", desc, earnedCredits, earnedTokens});
        }
    } catch (...) {
    }

    std::filesystem::remove(processing, ec);
    return summary;
}

void LocalWallet::Reset() {
    credits_ = kStartingCredits;
    tournamentTokens_ = kStartingTokens;
    matchesRewarded_ = 0;
    totalItemsClaimed_ = 0;
    lastDailyClaimDate_.clear();
    history_.clear();
    PushHistory({CurrentLocalTimestamp(), "Reset", "Wallet reset to starting balance", 0, 0});
}

void LocalWallet::PushHistory(WalletEntry entry) {
    history_.insert(history_.begin(), std::move(entry));
    if (static_cast<int>(history_.size()) > kMaxHistory) {
        history_.resize(static_cast<size_t>(kMaxHistory));
    }
}

}  // namespace rs::backend
