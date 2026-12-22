#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

namespace rs::app {

// Pure normalization, hashing, and parsing helpers shared with unit tests.
std::string NormalizeAccessDiscordId(const std::string& raw);
std::string NormalizeAccessEpicId(const std::string& raw);
std::string NormalizeAccessSteamId(const std::string& raw);
std::string ComputeAccessBanHash(const std::string& kind, const std::string& normalizedId);
bool ParseAccessBanHashesJson(const std::string& jsonText, std::unordered_set<std::string>& outHashes);

// Privacy-preserving local access check: downloads ONLY salted SHA-256 hashes
// from GET /access/ban-hashes and compares locally observed Discord/Epic/Steam
// identifiers on-device. Never uploads user identifiers.
class AccessPolicy {
public:
    static AccessPolicy& Instance();

    void Start();
    void Stop();

    void ObserveDiscordId(const std::string& discordId, bool fromLiveDiscordIpc = false);
    void ObserveGamePrimaryId(const std::string& primaryId);
    void RefreshNow();

    bool IsRevoked() const { return revoked_.load(std::memory_order_relaxed); }
    bool IsChecking() const { return checking_.load(std::memory_order_relaxed); }

    ~AccessPolicy();

private:
    void Run();
    void LoadCacheLocked();
    void SavePolicyCache(const std::string& rawJson);
    void SaveSeenCacheLocked();
    void ScanLocalAccountsLocked();
    void ProbeDiscordIpcOnce();
    void ReevaluateLocked();

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    bool started_ = false;
    bool stopping_ = false;
    bool refreshRequested_ = false;

    std::unordered_set<std::string> bannedHashes_;
    std::string liveDiscordIpcHash_;
    std::string linkedDiscordHash_;
    std::unordered_set<std::string> localGameHashes_;

    std::atomic<bool> revoked_{false};
    std::atomic<bool> checking_{false};
};

}  // namespace rs::app
