#include "backend/OfflineGraphics.h"

#include <d3d12.h>
#include <dxgi.h>
#include <tlhelp32.h>
#include <wrl/client.h>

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
    out << "enabled=1\nquality=" << (settings.rays ? 3 + settings.rayQuality : settings.offlineQuality) << "\nupscale=" << (!settings.upscale ? 0 : settings.upscaler ? 1 : 2)
        << "\nkey=" << settings.compareKey << '\n';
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

void ChangeCompareKey(int key) {
    const auto folder = Notes(), path = folder / L"settings.ini", temp = folder / L"settings.tmp";
    std::ifstream in(path, std::ios::binary);
    if (folder.empty() || !in) return;
    const std::string before{std::istreambuf_iterator<char>(in), {}};
    in.close();
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << offline::WithKey(before, key);
    out.close();
    // The game may be reading it at this moment.
    for (int attempt = 0; out && attempt < 5; ++attempt) {
        if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return;
        Sleep(10);
    }
    std::error_code ec; std::filesystem::remove(temp, ec);
}

bool RayTracingSupported() {
    using Microsoft::WRL::ComPtr;
    const HMODULE library = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto create = library ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void*>(GetProcAddress(library, "D3D12CreateDevice"))) : nullptr;
    ComPtr<IDXGIFactory1> factory;
    if (!create || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf())); ++i) {
        DXGI_ADAPTER_DESC1 desc{}; ComPtr<ID3D12Device> device;
        if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) ||
            FAILED(create(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) continue;
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 rays{}; D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_5};
        if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &rays, sizeof rays)) && rays.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 &&
            SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof model)) && model.HighestShaderModel >= D3D_SHADER_MODEL_6_5) return true;
    }
    return false;
}

void StopOfflineGraphics() {
    std::lock_guard lock(mutex);
    stop = true;
    if (worker.joinable()) worker.join();
}

bool RemoveOfflineGraphics(const std::filesystem::path& game) {
    StopOfflineGraphics();
    if (!game.empty() && !Look(Binaries(game) / L"RocketLeague.exe").game) try { RestoreRenderScale(); } catch (const std::exception&) {}  // tried again at the next start
    return game.empty() || offline::Remove(Binaries(game));
}

bool ArmOfflineGraphics(const std::filesystem::path& game, const EngineStyleSettings& settings, std::string& error) {
    const auto folder = Binaries(game), exe = folder / L"RocketLeague.exe";
    if (!RemoveOfflineGraphics(game)) { error = "The last game without the anti-cheat is still open. Close Rocket League and try again."; return false; }
    std::error_code ec;
    if (std::filesystem::exists(folder / offline::kLive, ec)) {
        error = std::string("Another graphics mod is installed (d3d11.dll in Rocket League's Binaries\\Win64 folder). Remove it to use ") + settings.Name() + ".";
        return false;
    }
    if (const auto seen = Look(exe); seen.antiCheat) {
        error = "Easy Anti-Cheat is still running. Close the game that uses it, wait a few seconds and try again.";
        return false;
    }
    std::string scaleError;
    if (settings.upscale && !LowerRenderScale(settings.upscale, scaleError)) { error = "Upscaling could not be turned on. " + scaleError; return false; }
    if (!WriteSettings(settings) || !WriteLayer(folder / offline::kParked)) {
        offline::Remove(folder);
        if (settings.upscale) try { RestoreRenderScale(); } catch (const std::exception&) {}
        error = std::string(settings.Name()) + " could not be written to Rocket League's folder.";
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
        // The session can end while the game is open. The player's own render scale comes back once it closed.
        while (!stop && Look(exe).game) Sleep(500);
        if (!stop) try { RestoreRenderScale(); } catch (const std::exception&) {}  // tried again at the next start
    });
    return true;
}
}  // namespace rs::backend
