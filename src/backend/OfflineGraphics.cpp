#include "backend/OfflineGraphics.h"

#include <tlhelp32.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "backend/OfflineLayerResource.h"

namespace rs::backend {
namespace {
std::atomic<offline::State> state{offline::State::Off};
std::mutex mutex;
std::thread worker;
std::atomic_bool stop{false};

std::filesystem::path Binaries(const std::filesystem::path& game) { return game / L"Binaries/Win64"; }

offline::Seen Look(const std::filesystem::path& exe) {
    offline::Seen seen;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return seen;
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        for (const wchar_t* name : {L"RocketLeague_EAC.exe", L"EasyAntiCheat_EOS.exe", L"EasyAntiCheat.exe"})
            if (_wcsicmp(entry.szExeFile, name) == 0) seen.antiCheat = true;
        if (_wcsicmp(entry.szExeFile, exe.filename().c_str()) != 0) continue;
        // Another copy of the game does not count.
        wchar_t path[32768]{}; DWORD size = 32768; bool other = false;
        if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID)) {
            std::error_code ec;
            if (QueryFullProcessImageNameW(process, 0, path, &size)) other = !std::filesystem::equivalent(path, exe, ec) && !ec;
            CloseHandle(process);
        }
        if (!other) seen.game = true;
    }
    CloseHandle(snapshot);
    return seen;
}

std::filesystem::path Notes() {
    wchar_t local[32768]{};
    return GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768) ? std::filesystem::path(local) / L"RocketSwapRS/OfflineGraphics" : std::filesystem::path{};
}

bool WriteSettings(const EngineStyleSettings& settings) {
    const auto folder = Notes();
    if (folder.empty()) return false;
    std::error_code ec; std::filesystem::create_directories(folder, ec);
    std::filesystem::remove(folder / L"starting", ec);
    std::ofstream out(folder / L"settings.ini", std::ios::trunc);
    out << "enabled=1\nquality=" << settings.offlineQuality << '\n';
    out.close();
    return !!out;
}

bool WriteLayer(const std::filesystem::path& file) {
    const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(ROCKETSWAP_OFFLINE_LAYER), RT_RCDATA);
    const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes) return false;
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char*>(bytes), SizeofResource(nullptr, found));
    out.close();
    return !!out;
}
}  // namespace

offline::State OfflineGraphicsState() { return state.load(); }

void StopOfflineGraphics() {
    std::lock_guard lock(mutex);
    stop = true;
    if (worker.joinable()) worker.join();
}

bool RemoveOfflineGraphics(const std::filesystem::path& game) {
    StopOfflineGraphics();
    return game.empty() || offline::Remove(Binaries(game));
}

bool ArmOfflineGraphics(const std::filesystem::path& game, const EngineStyleSettings& settings, std::string& error) {
    const auto folder = Binaries(game), exe = folder / L"RocketLeague.exe";
    if (!RemoveOfflineGraphics(game)) { error = "The last UE6 Offline session is still open. Close Rocket League and try again."; return false; }
    std::error_code ec;
    if (std::filesystem::exists(folder / offline::kLive, ec)) {
        error = "Another graphics mod is installed (d3d11.dll in Rocket League's Binaries\\Win64 folder). Remove it to use UE6 Offline.";
        return false;
    }
    if (const auto seen = Look(exe); seen.antiCheat) {
        error = "Easy Anti-Cheat is still running. Close the game that uses it, wait a few seconds and try again.";
        return false;
    }
    if (!WriteSettings(settings) || !WriteLayer(folder / offline::kParked)) {
        offline::Remove(folder);
        error = "UE6 Offline could not be written to Rocket League's folder.";
        return false;
    }
    std::lock_guard lock(mutex);
    stop = false; state = offline::State::Waiting;
    worker = std::thread([folder, exe] {
        offline::Session session(folder, GetTickCount64());
        while (!stop && !session.Over()) {
            auto seen = Look(exe);
            std::error_code ignored; seen.starting = std::filesystem::exists(Notes() / L"starting", ignored);
            state = session.Step(seen, GetTickCount64());
            Sleep(session.Current() == offline::State::Running ? 500 : 20);
        }
        // While the game still runs, the layer stays parked until the next start of RocketSwap.
        if (!session.Over()) { offline::Remove(folder); state = offline::State::Off; }
    });
    return true;
}
}  // namespace rs::backend
