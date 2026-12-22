#include "app/AccessPolicy.h"

#include "app/DiscordPresenceProtocol.h"
#include "app/ProjectLinks.h"

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <vector>

#include <nlohmann/json.hpp>

namespace rs::app {
namespace {

using Json = nlohmann::json;

constexpr const char* kBanHashPrefix = "rocketswap-ban-v1";
constexpr size_t kMaxPolicyResponseBytes = 4 * 1024 * 1024;  // 4 MiB safety cap
constexpr auto kRefreshInterval = std::chrono::minutes(5);

std::string TrimAscii(const std::string& raw) {
    size_t start = 0;
    while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start]))) ++start;
    size_t end = raw.size();
    while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1]))) --end;
    return raw.substr(start, end - start);
}

bool IsLowerHex64(const std::string& value) {
    if (value.size() != 64) return false;
    for (char ch : value) {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    }
    return true;
}

std::string Sha256Hex(const std::string& input) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<unsigned char, 32> digest{};
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0) {
        if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
            const bool fed = input.empty() ||
                BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                               static_cast<ULONG>(input.size()), 0) >= 0;
            if (fed && BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0) {
                ok = true;
            }
            BCryptDestroyHash(hash);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    if (!ok) return {};
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (unsigned char b : digest) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

std::filesystem::path LocalAppDataPath() {
    wchar_t buf[32768]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0 || len >= std::size(buf)) return {};
    return std::filesystem::path(buf);
}

std::filesystem::path RocketSwapDataRoot() {
    const auto local = LocalAppDataPath();
    if (local.empty()) return {};
    return local / L"RocketSwapRS";
}

void WriteAtomicText(const std::filesystem::path& path, const std::string& bytes) {
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return;
    auto stage = path;
    stage += L".tmp";
    {
        std::ofstream out(stage, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) {
            std::filesystem::remove(stage, ec);
            return;
        }
    }
    if (!MoveFileExW(stage.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(stage, ec);
    }
}

std::string ReadSmallFile(const std::filesystem::path& path, size_t maxBytes) {
    if (path.empty()) return {};
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size == 0 || size > maxBytes) return {};
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string contents(static_cast<size_t>(size), '\0');
    in.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    return in ? contents : std::string{};
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

bool FetchBanHashesJson(std::string& outBody) {
    const std::wstring baseUrl = Utf8ToWide(ROCKETSWAP_TITLES_API_URL);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    if (!WinHttpCrackUrl(baseUrl.c_str(), 0, 0, &uc)) return false;

    HINTERNET session = WinHttpOpen(L"RocketSwap/2.8", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 5000, 5000, 5000, 8000);

    HINTERNET conn = WinHttpConnect(session, host, uc.nPort, 0);
    if (!conn) {
        WinHttpCloseHandle(session);
        return false;
    }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, L"GET", L"/access/ban-hashes", nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                                WINHTTP_NO_HEADER_INDEX) && status == 200) {
            std::string body;
            DWORD avail = 0;
            bool truncated = false;
            while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
                if (body.size() + avail > kMaxPolicyResponseBytes) {
                    truncated = true;
                    break;
                }
                const size_t offset = body.size();
                body.resize(offset + avail);
                DWORD read = 0;
                if (!WinHttpReadData(req, body.data() + offset, avail, &read)) {
                    truncated = true;
                    break;
                }
                body.resize(offset + read);
            }
            if (!truncated && !body.empty()) {
                outBody = std::move(body);
                ok = true;
            }
        }
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok;
}

bool PipeReadExact(HANDLE pipe, void* data, DWORD size, ULONGLONG deadline) {
    auto* cursor = static_cast<unsigned char*>(data);
    while (size > 0) {
        if (GetTickCount64() >= deadline) return false;
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (available == 0) {
            Sleep(10);
            continue;
        }
        DWORD read = 0;
        if (!ReadFile(pipe, cursor, std::min(size, available), &read, nullptr) || read == 0) return false;
        cursor += read;
        size -= read;
    }
    return true;
}

// Performs a fast, silent Discord IPC handshake solely to read the READY user ID,
// then closes the pipe immediately without setting any Rich Presence activity.
std::string ProbeLocalDiscordClientUserId() {
    const std::string clientId = ROCKETSWAP_DISCORD_CLIENT_ID;
    if (clientId.empty()) return {};

    for (int index = 0; index < 10; ++index) {
        const std::wstring pipeName = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(index);
        HANDLE pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) continue;

        const std::string payload = Json{{"v", 1}, {"client_id", clientId}}.dump();
        const std::uint32_t header[2] = {0u, static_cast<std::uint32_t>(payload.size())};
        DWORD written = 0;
        const bool sent = WriteFile(pipe, header, sizeof(header), &written, nullptr) && written == sizeof(header) &&
                          WriteFile(pipe, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr) &&
                          written == static_cast<DWORD>(payload.size());
        std::string userId;
        if (sent) {
            const ULONGLONG deadline = GetTickCount64() + 1500;
            std::uint32_t replyHeader[2]{};
            if (PipeReadExact(pipe, replyHeader, sizeof(replyHeader), deadline) &&
                replyHeader[0] == 1u && replyHeader[1] > 0u && replyHeader[1] <= 1024u * 1024u) {
                std::string replyBody(replyHeader[1], '\0');
                if (PipeReadExact(pipe, replyBody.data(), replyHeader[1], deadline)) {
                    userId = ExtractPresenceReadyUserId(replyBody);
                }
            }
        }
        CloseHandle(pipe);
        if (!userId.empty()) return userId;
    }
    return {};
}

std::vector<std::string> CollectLocalEpicIds(const std::filesystem::path& localAppData) {
    std::vector<std::string> out;
    if (localAppData.empty()) return out;

    // 1. Old Epic Games Launcher: Saved\Data\<account>.dat (or OC_<account>.dat)
    std::error_code ec;
    std::filesystem::directory_iterator it(localAppData / L"EpicGamesLauncher" / L"Saved" / L"Data", ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        std::error_code fileEc;
        if (!it->is_regular_file(fileEc) || fileEc || it->path().extension() != L".dat") continue;
        std::string stem = it->path().stem().string();
        if (stem.rfind("OC_", 0) == 0) stem.erase(0, 3);
        const std::string normalized = NormalizeAccessEpicId(stem);
        if (!normalized.empty()) out.push_back(normalized);
    }

    // 2. New Epic Games Launcher (com.epicgames.eglv2): auth\retained-accounts.json
    const std::string retained = ReadSmallFile(
        localAppData / L"com.epicgames.eglv2" / L"auth" / L"retained-accounts.json", 1024 * 1024);
    if (!retained.empty()) {
        const Json root = Json::parse(retained, nullptr, false);
        if (root.is_object() && root.contains("prod") && root["prod"].is_array()) {
            for (const auto& entry : root["prod"]) {
                if (!entry.is_object() || !entry.contains("account_id") || !entry["account_id"].is_string()) continue;
                const std::string normalized = NormalizeAccessEpicId(entry["account_id"].get<std::string>());
                if (!normalized.empty()) out.push_back(normalized);
            }
        }
    }
    return out;
}

std::vector<std::string> CollectLocalSteamIds() {
    std::vector<std::string> out;

    // 1. Currently active Steam user (Steam3 ID -> Steam64)
    DWORD activeUser = 0;
    DWORD size = sizeof(activeUser);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser",
                     RRF_RT_REG_DWORD, nullptr, &activeUser, &size) == ERROR_SUCCESS && activeUser > 0) {
        const std::uint64_t steam64 = 76561197960265728ULL + static_cast<std::uint64_t>(activeUser);
        const std::string normalized = NormalizeAccessSteamId(std::to_string(steam64));
        if (!normalized.empty()) out.push_back(normalized);
    }

    // 2. Steam loginusers.vdf
    wchar_t steamPathBuf[4096]{};
    DWORD pathSize = sizeof(steamPathBuf);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath",
                     RRF_RT_REG_SZ, nullptr, steamPathBuf, &pathSize) == ERROR_SUCCESS) {
        const std::filesystem::path loginUsers = std::filesystem::path(steamPathBuf) / L"config" / L"loginusers.vdf";
        const std::string text = ReadSmallFile(loginUsers, 512 * 1024);
        if (!text.empty()) {
            static const std::regex kSteam64Pattern("\"\\s*(7656119[0-9]{10})\\s*\"");
            for (std::sregex_iterator iter(text.begin(), text.end(), kSteam64Pattern), end; iter != end; ++iter) {
                const std::string normalized = NormalizeAccessSteamId((*iter)[1].str());
                if (!normalized.empty()) out.push_back(normalized);
            }
        }
    }
    return out;
}

}  // namespace

std::string NormalizeAccessDiscordId(const std::string& raw) {
    const std::string s = TrimAscii(raw);
    if (s.size() < 15 || s.size() > 25) return {};
    for (char ch : s) {
        if (ch < '0' || ch > '9') return {};
    }
    return s;
}

std::string NormalizeAccessEpicId(const std::string& raw) {
    std::string s = TrimAscii(raw);
    if (s.size() > 2 && (s.ends_with("/0") || s.ends_with("|0"))) s.resize(s.size() - 2);
    if (s.size() > 5) {
        std::string prefix = s.substr(0, 5);
        std::transform(prefix.begin(), prefix.end(), prefix.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (prefix == "epic|") s.erase(0, 5);
    }
    if (s.size() != 32) return {};
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'F') ch = static_cast<char>(ch + 32);
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return {};
    }
    return s;
}

std::string NormalizeAccessSteamId(const std::string& raw) {
    std::string s = TrimAscii(raw);
    if (s.size() > 2 && (s.ends_with("/0") || s.ends_with("|0"))) s.resize(s.size() - 2);
    if (s.size() > 6) {
        std::string prefix = s.substr(0, 6);
        std::transform(prefix.begin(), prefix.end(), prefix.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (prefix == "steam|") s.erase(0, 6);
    }
    if (s.size() != 17 || !s.starts_with("7656119")) return {};
    for (char ch : s) {
        if (ch < '0' || ch > '9') return {};
    }
    return s;
}

std::string ComputeAccessBanHash(const std::string& kind, const std::string& normalizedId) {
    if (kind.empty() || normalizedId.empty()) return {};
    return Sha256Hex(std::string(kBanHashPrefix) + ":" + kind + ":" + normalizedId);
}

bool ParseAccessBanHashesJson(const std::string& jsonText, std::unordered_set<std::string>& outHashes) {
    if (jsonText.empty() || jsonText.size() > kMaxPolicyResponseBytes) return false;
    const Json parsed = Json::parse(jsonText, nullptr, false);
    if (!parsed.is_object()) return false;
    if (parsed.value("version", 0) != 1) return false;
    const auto it = parsed.find("hashes");
    if (it == parsed.end() || !it->is_array()) return false;

    std::unordered_set<std::string> hashes;
    hashes.reserve(it->size());
    for (const auto& entry : *it) {
        if (!entry.is_string()) continue;
        std::string value = entry.get<std::string>();
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (IsLowerHex64(value)) {
            hashes.insert(std::move(value));
        }
    }
    outHashes = std::move(hashes);
    return true;
}

AccessPolicy& AccessPolicy::Instance() {
    static AccessPolicy instance;
    return instance;
}

AccessPolicy::~AccessPolicy() { Stop(); }

void AccessPolicy::Start() {
    std::lock_guard lock(mutex_);
    if (started_) return;
    started_ = true;
    stopping_ = false;
    LoadCacheLocked();
    ScanLocalAccountsLocked();
    ReevaluateLocked();
    worker_ = std::thread(&AccessPolicy::Run, this);
}

void AccessPolicy::Stop() {
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        stopping_ = true;
        started_ = false;
    }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AccessPolicy::ObserveDiscordId(const std::string& discordId, bool fromLiveDiscordIpc) {
    const std::string normalized = NormalizeAccessDiscordId(discordId);
    if (normalized.empty()) return;
    const std::string hash = ComputeAccessBanHash("discord", normalized);
    if (hash.empty()) return;

    std::lock_guard lock(mutex_);
    bool changed = false;
    if (fromLiveDiscordIpc) {
        if (liveDiscordIpcHash_ != hash) {
            liveDiscordIpcHash_ = hash;
            changed = true;
        }
    } else {
        if (linkedDiscordHash_ != hash) {
            linkedDiscordHash_ = hash;
            changed = true;
        }
    }
    if (changed) {
        SaveSeenCacheLocked();
        ReevaluateLocked();
    }
}

void AccessPolicy::ObserveGamePrimaryId(const std::string& primaryId) {
    std::string hash;
    if (const std::string epic = NormalizeAccessEpicId(primaryId); !epic.empty()) {
        hash = ComputeAccessBanHash("epic", epic);
    } else if (const std::string steam = NormalizeAccessSteamId(primaryId); !steam.empty()) {
        hash = ComputeAccessBanHash("steam", steam);
    }
    if (hash.empty()) return;

    std::lock_guard lock(mutex_);
    if (localGameHashes_.insert(hash).second) {
        ReevaluateLocked();
    }
}

void AccessPolicy::RefreshNow() {
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        refreshRequested_ = true;
    }
    wake_.notify_all();
}

void AccessPolicy::LoadCacheLocked() {
    const auto root = RocketSwapDataRoot();
    if (root.empty()) return;

    const std::string policyJson = ReadSmallFile(root / L"access-policy.json", kMaxPolicyResponseBytes);
    if (!policyJson.empty()) {
        std::unordered_set<std::string> cached;
        if (ParseAccessBanHashesJson(policyJson, cached)) {
            bannedHashes_ = std::move(cached);
        }
    }

    const std::string seenJson = ReadSmallFile(root / L"access-seen.json", 64 * 1024);
    if (!seenJson.empty()) {
        const Json parsed = Json::parse(seenJson, nullptr, false);
        if (parsed.is_object()) {
            const std::string ipcHash = parsed.value("ipc", std::string{});
            if (IsLowerHex64(ipcHash)) liveDiscordIpcHash_ = ipcHash;
            const std::string linkedHash = parsed.value("linked", std::string{});
            if (IsLowerHex64(linkedHash)) linkedDiscordHash_ = linkedHash;
        }
    }
}

void AccessPolicy::SavePolicyCache(const std::string& rawJson) {
    const auto root = RocketSwapDataRoot();
    if (root.empty()) return;
    WriteAtomicText(root / L"access-policy.json", rawJson);
}

void AccessPolicy::SaveSeenCacheLocked() {
    const auto root = RocketSwapDataRoot();
    if (root.empty()) return;
    Json payload{{"version", 1}};
    if (!liveDiscordIpcHash_.empty()) payload["ipc"] = liveDiscordIpcHash_;
    if (!linkedDiscordHash_.empty()) payload["linked"] = linkedDiscordHash_;
    WriteAtomicText(root / L"access-seen.json", payload.dump());
}

void AccessPolicy::ScanLocalAccountsLocked() {
    const auto localAppData = LocalAppDataPath();
    localGameHashes_.clear();

    for (const auto& epicId : CollectLocalEpicIds(localAppData)) {
        const std::string hash = ComputeAccessBanHash("epic", epicId);
        if (!hash.empty()) localGameHashes_.insert(hash);
    }
    for (const auto& steamId : CollectLocalSteamIds()) {
        const std::string hash = ComputeAccessBanHash("steam", steamId);
        if (!hash.empty()) localGameHashes_.insert(hash);
    }

    // Also inspect connected-game.json written by the local game bridge if present.
    const auto root = RocketSwapDataRoot();
    if (!root.empty()) {
        const std::string connected = ReadSmallFile(root / L"DeveloperTitles" / L"connected-game.json", 64 * 1024);
        if (!connected.empty()) {
            const Json parsed = Json::parse(connected, nullptr, false);
            if (parsed.is_object()) {
                const std::string primary = parsed.value("primaryId", std::string{});
                if (const std::string epic = NormalizeAccessEpicId(primary); !epic.empty()) {
                    localGameHashes_.insert(ComputeAccessBanHash("epic", epic));
                } else if (const std::string steam = NormalizeAccessSteamId(primary); !steam.empty()) {
                    localGameHashes_.insert(ComputeAccessBanHash("steam", steam));
                }
            }
        }
    }
}

void AccessPolicy::ProbeDiscordIpcOnce() {
    const std::string userId = ProbeLocalDiscordClientUserId();
    if (!userId.empty()) {
        ObserveDiscordId(userId, /*fromLiveDiscordIpc=*/true);
    }
}

void AccessPolicy::ReevaluateLocked() {
    bool matched = false;
    if (!bannedHashes_.empty()) {
        if (!liveDiscordIpcHash_.empty() && bannedHashes_.count(liveDiscordIpcHash_) > 0) {
            matched = true;
        }
        if (!matched && !linkedDiscordHash_.empty() && bannedHashes_.count(linkedDiscordHash_) > 0) {
            matched = true;
        }
        if (!matched) {
            for (const auto& gameHash : localGameHashes_) {
                if (bannedHashes_.count(gameHash) > 0) {
                    matched = true;
                    break;
                }
            }
        }
    }
    revoked_.store(matched, std::memory_order_relaxed);
}

void AccessPolicy::Run() {
    while (true) {
        checking_.store(true, std::memory_order_relaxed);

        // 1. Re-scan local Epic/Steam accounts and silently check Discord IPC.
        {
            std::lock_guard lock(mutex_);
            ScanLocalAccountsLocked();
            ReevaluateLocked();
        }
        ProbeDiscordIpcOnce();

        // 2. Fetch fresh salted SHA-256 ban hashes from rocket-swap-auth.
        std::string body;
        if (FetchBanHashesJson(body)) {
            std::unordered_set<std::string> fresh;
            if (ParseAccessBanHashesJson(body, fresh)) {
                SavePolicyCache(body);
                std::lock_guard lock(mutex_);
                bannedHashes_ = std::move(fresh);
                ReevaluateLocked();
            }
        }

        checking_.store(false, std::memory_order_relaxed);

        std::unique_lock lock(mutex_);
        refreshRequested_ = false;
        wake_.wait_for(lock, kRefreshInterval, [this] { return stopping_ || refreshRequested_; });
        if (stopping_) break;
    }
}

}  // namespace rs::app
