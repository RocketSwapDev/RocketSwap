#include "backend/EpicAntiCheat.h"

#include <windows.h>
#include <shlobj.h>
#include <exdisp.h>
#include <shellapi.h>
#include <shldisp.h>
#include <tlhelp32.h>
#include <wrl/client.h>
#undef ShellExecute  // also the name of a function in IShellDispatch2

#include <atomic>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "backend/EpicAccount.h"
#include "backend/EpicLaunchOptions.h"

namespace rs::backend {
namespace {
namespace fs = std::filesystem;
using epic_options::Options;
using Json = nlohmann::json;

constexpr wchar_t kPutBack[] = L"--epic-put-back ";
constexpr wchar_t kOneAtATime[] = L"Local\\RocketSwapRS.EpicAntiCheat";
constexpr ULONGLONG kAfterGame = 15000;   // Epic saves play time and cloud files first
constexpr ULONGLONG kForGame = 200000;    // the game never opened

struct Process { DWORD id = 0, parent = 0; std::wstring name; };
std::vector<Process> Processes() {
    std::vector<Process> all;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return all;
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
        all.push_back({entry.th32ProcessID, entry.th32ParentProcessID, entry.szExeFile});
    CloseHandle(snapshot);
    return all;
}
bool GameRunning() {
    for (const auto& process : Processes()) if (_wcsicmp(process.name.c_str(), L"RocketLeague.exe") == 0) return true;
    return false;
}

fs::path Local() {
    wchar_t local[32768]{};
    return GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768) ? fs::path(local) : fs::path{};
}
fs::path RecordFile() { return Local() / L"RocketSwapRS/OfflineGraphics/epic-launch-options.json"; }
bool Recorded() { std::error_code ec; return fs::is_regular_file(RecordFile(), ec); }

// Two RocketSwap processes never change Epic at the same time.
struct Turn {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, kOneAtATime);
    Turn() { if (mutex) WaitForSingleObject(mutex, 30000); }
    ~Turn() { if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); } }
};

// ---------------------------------------------------------------- Epic's settings file
struct Text { std::string utf8; bool wide = false, read = false; };
Text Load(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::string bytes((std::istreambuf_iterator<char>(in)), {});
    if (bytes.size() < 2 || bytes[0] != '\xff' || bytes[1] != '\xfe') return {bytes, false, !in.bad()};
    // Epic writes UTF-16 when a name in it needs that.
    const auto* text = reinterpret_cast<const wchar_t*>(bytes.data() + 2);
    const int length = static_cast<int>(bytes.size() / 2 - 1);
    std::string utf8(length ? WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr) : 0, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, utf8.data(), static_cast<int>(utf8.size()), nullptr, nullptr);
    return {utf8, true, !in.bad()};
}
bool Save(const fs::path& file, const Text& text) {
    std::string bytes = text.utf8;
    if (text.wide) {
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), static_cast<int>(wide.size()));
        bytes = "\xff\xfe" + std::string(reinterpret_cast<const char*>(wide.data()), wide.size() * sizeof(wchar_t));
    }
    const fs::path temp = file.wstring() + L".rocketswap";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (out && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    std::error_code ec; fs::remove(temp, ec);
    return false;
}

// ---------------------------------------------------------------- what RocketSwap changed
struct Record { fs::path settings; std::string account; Options before, after; };
Json ToJson(const Options& options) {
    return {{"enabled", options.enabled ? Json(*options.enabled) : Json()}, {"commands", options.commands ? Json(*options.commands) : Json()}};
}
Options FromJson(const Json& json) {
    const auto read = [&](const char* name) { const auto& value = json.at(name); return value.is_null() ? std::nullopt : std::optional(value.get<std::string>()); };
    return {read("enabled"), read("commands")};
}
std::optional<Record> LoadRecord(const fs::path& file) try {
    Json json; std::ifstream(file) >> json;
    return Record{fs::u8path(json.at("settings").get<std::string>()), json.at("account"), FromJson(json.at("before")), FromJson(json.at("after"))};
} catch (...) { return std::nullopt; }
bool SaveRecord(const fs::path& file, const Record& record) try {
    std::error_code ec; fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::trunc);
    const auto path = record.settings.u8string();
    out << Json{{"settings", std::string(path.begin(), path.end())}, {"account", record.account}, {"before", ToJson(record.before)}, {"after", ToJson(record.after)}}.dump(2);
    out.close();
    return !!out;
} catch (...) { return false; }

// ---------------------------------------------------------------- the Epic Games Launcher
bool Under(const fs::path& file, const fs::path& folder) {
    const auto base = folder.native();
    return file.native().size() > base.size() && _wcsnicmp(file.c_str(), base.c_str(), base.size()) == 0 && file.native()[base.size()] == L'\\';
}
std::vector<DWORD> LauncherIds(const fs::path& launcher, const std::vector<Process>& all) {
    // Its Portal folder. Windows reports running programs by their real path, also behind a folder link.
    std::error_code ec;
    const auto folder = fs::weakly_canonical(launcher, ec).parent_path().parent_path().parent_path();
    std::vector<DWORD> ids;
    for (const auto& process : all) {
        if (_wcsicmp(process.name.c_str(), launcher.filename().c_str()) != 0) continue;
        wchar_t path[32768]{}; DWORD size = 32768; bool ours = true;
        if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process.id)) {
            if (QueryFullProcessImageNameW(handle, 0, path, &size)) ours = Under(fs::weakly_canonical(path, ec), folder);
            CloseHandle(handle);
        }
        if (ours) ids.push_back(process.id);
    }
    return ids;
}
// Epic has no way to ask it to quit: closing its window only hides it. Windows ends it the same way when the PC shuts down.
bool End(DWORD id) {
    const HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id);
    if (!process) return GetLastError() == ERROR_INVALID_PARAMETER;   // already gone
    TerminateProcess(process, 0);
    const bool gone = WaitForSingleObject(process, 8000) == WAIT_OBJECT_0;
    CloseHandle(process);
    return gone;
}
bool CloseLauncher(const fs::path& launcher, const fs::path& settings, bool& wasOpen) {
    const auto before = Load(settings);
    // Epic could be writing its settings just when it is ended.
    const struct Whole { const fs::path& file; const Text& before; ~Whole() { if (Load(file).utf8.size() * 2 < before.utf8.size()) Save(file, before); } } whole{settings, before};
    std::vector<DWORD> ended;
    for (int attempt = 0; attempt < 5; ++attempt) {
        const auto all = Processes();
        const auto ids = LauncherIds(launcher, all);
        // Its web pages would keep its files locked.
        for (const auto& process : all)
            if (_wcsicmp(process.name.c_str(), L"EpicWebHelper.exe") == 0 && std::find(ended.begin(), ended.end(), process.parent) != ended.end()) End(process.id);
        if (ids.empty()) return true;
        wasOpen = true;
        for (const DWORD id : ids) { if (!End(id)) return false; ended.push_back(id); }
        Sleep(300);
    }
    return false;
}
void OpenLauncher(const fs::path& launcher) {
    if (OpenAsPlayer(launcher.wstring(), L"-silent")) return;
    std::wstring command = L"\"" + launcher.wstring() + L"\" -silent";
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    if (!CreateProcessW(launcher.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, launcher.parent_path().c_str(), &startup, &process)) {
        ShellExecuteW(nullptr, L"open", launcher.c_str(), L"-silent", launcher.parent_path().c_str(), SW_SHOWNORMAL);  // set to run as administrator
        return;
    }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
}

constexpr char kCannotClose[] = "The Epic Games Launcher could not be closed.";
constexpr char kCannotWrite[] = "Epic's launch options could not be changed.";

// Epic is closed. Changes the two lines and checks that they arrived.
bool Change(const fs::path& settings, const std::string& account, const Options& options) {
    auto text = Load(settings);
    if (!text.read) return false;
    text.utf8 = epic_options::Write(text.utf8, account, options);
    return Save(settings, text) && epic_options::Read(Load(settings).utf8, account) == options;
}

// ---------------------------------------------------------------- in the background
std::mutex mutex;
std::thread worker;
std::atomic_bool stop{false}, watching{false}, busy{false};
std::atomic<EpicPlan> plan{EpicPlan::Normal};
std::mutex newsMutex;
std::pair<bool, std::string> news;

void Tell(bool good, std::string text) { std::lock_guard lock(newsMutex); news = {good, std::move(text)}; }
void StopWorker() {
    std::lock_guard lock(mutex);
    stop = true;
    if (worker.joinable()) worker.join();
    stop = watching = busy = false;
}
bool PutBack(bool reopen, std::string& why) {
    EpicPlace place;
    return FindEpic(place, why) && EpicAntiCheatOn(place, reopen, why);
}
void PutBackAndTell() {
    std::string why;
    if (PutBack(true, why)) Tell(true, "Epic's anti-cheat is back on. You can play online again.");
    else Tell(false, why + " Rocket League still starts without the anti-cheat there, so online matches won't work. Use the button in the Unreal Engine tab.");
}
// Waits until the game was played and closed. False when it was told to stop first.
bool WaitForGame(ULONGLONG patience, const std::function<bool()>& cancel) {
    for (ULONGLONG since = GetTickCount64();;) {
        if (cancel()) return false;
        if (GameRunning()) { since = GetTickCount64(); patience = kAfterGame; }
        else if (GetTickCount64() - since >= patience) return true;
        Sleep(500);
    }
}
void Watch(ULONGLONG patience) {
    StopWorker();
    if (!Recorded()) return;
    std::lock_guard lock(mutex);
    watching = true;
    worker = std::thread([patience] {
        if (WaitForGame(patience, [] { return stop.load(); }) && Recorded()) PutBackAndTell();
        watching = false;
    });
}
}  // namespace

bool OpenAsPlayer(const std::wstring& file, const std::wstring& arguments) {
    using Microsoft::WRL::ComPtr;
    const HRESULT ready = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool opened = false;
    {
        ComPtr<IShellWindows> windows; ComPtr<IDispatch> desktop, background, application;
        ComPtr<IServiceProvider> services; ComPtr<IShellBrowser> browser; ComPtr<IShellView> view;
        ComPtr<IShellFolderViewDual> folder; ComPtr<IShellDispatch2> shell;
        VARIANT where{}, none{}; where.vt = VT_I4; where.lVal = CSIDL_DESKTOP;
        long window = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows))) &&
            windows->FindWindowSW(&where, &none, SWC_DESKTOP, &window, SWFO_NEEDDISPATCH, &desktop) == S_OK &&
            SUCCEEDED(desktop.As(&services)) && SUCCEEDED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) &&
            SUCCEEDED(browser->QueryActiveShellView(&view)) && SUCCEEDED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background))) &&
            SUCCEEDED(background.As(&folder)) && SUCCEEDED(folder->get_Application(&application)) && SUCCEEDED(application.As(&shell))) {
            VARIANT options{}, show{}; show.vt = VT_I4; show.lVal = SW_SHOWNORMAL;
            options.vt = VT_BSTR; options.bstrVal = SysAllocString(arguments.c_str());
            const BSTR name = SysAllocString(file.c_str());
            opened = SUCCEEDED(shell->ShellExecute(name, options, none, none, show));
            SysFreeString(name); VariantClear(&options);
        }
    }
    if (SUCCEEDED(ready)) CoUninitialize();
    return opened;
}

bool FindEpic(EpicPlace& place, std::string& why) {
    wchar_t command[32768]{}; DWORD size = sizeof(command); int count = 0;
    if (RegGetValueW(HKEY_CLASSES_ROOT, L"com.epicgames.launcher\\shell\\open\\command", nullptr, RRF_RT_REG_SZ, nullptr, command, &size) == ERROR_SUCCESS)
        if (wchar_t** arguments = CommandLineToArgvW(command, &count)) { if (count) place.launcher = arguments[0]; LocalFree(arguments); }
    std::error_code ec;
    if (_wcsicmp(place.launcher.filename().c_str(), L"EpicGamesLauncher.exe") != 0 || !fs::is_regular_file(place.launcher, ec)) {
        why = "The Epic Games Launcher was not found."; return false;
    }
    const auto local = Local();
    fs::file_time_type newest{};
    for (const wchar_t* folder : {L"WindowsEditor", L"Windows"}) {
        const auto file = local / L"EpicGamesLauncher/Saved/Config" / folder / L"GameUserSettings.ini";
        const auto time = fs::last_write_time(file, ec);
        if (!ec && (place.settings.empty() || time > newest)) { place.settings = file; newest = time; }
    }
    place.account = DetectEpicAccountId(local);
    place.record = RecordFile();
    if (place.settings.empty() || place.account.empty()) { why = "Epic's settings were not found. Sign in to Epic once."; return false; }
    return true;
}

bool EpicAntiCheatOff(const EpicPlace& place, bool& closed, std::string& why) {
    const Turn turn;
    const auto now = Load(place.settings);
    if (!now.read) { why = "Epic's settings could not be read."; return false; }
    if (epic_options::WithoutAntiCheat(epic_options::Read(now.utf8, place.account))) return true;
    if (!CloseLauncher(place.launcher, place.settings, closed)) { why = kCannotClose; return false; }
    Record record{place.settings, place.account, epic_options::Read(Load(place.settings).utf8, place.account), {}};
    record.after = epic_options::AddFlag(record.before);
    if (SaveRecord(place.record, record) && Change(place.settings, place.account, record.after)) return true;
    why = kCannotWrite;
    if (epic_options::Read(Load(place.settings).utf8, place.account) == record.before) { std::error_code ec; fs::remove(place.record, ec); }
    if (closed) OpenLauncher(place.launcher);
    return false;
}

bool EpicAntiCheatOn(const EpicPlace& place, bool reopen, std::string& why) {
    const Turn turn;
    std::error_code ec;
    const auto record = LoadRecord(place.record);
    // The player may have changed the account since.
    const auto settings = record ? record->settings : place.settings;
    const auto account = record ? record->account : place.account;
    const auto now = Load(settings);
    if (!now.read) { why = "Epic's settings could not be read."; return false; }
    if (!epic_options::WithoutAntiCheat(epic_options::Read(now.utf8, account))) { fs::remove(place.record, ec); return true; }
    bool wasOpen = false;
    if (!CloseLauncher(place.launcher, settings, wasOpen)) { why = kCannotClose; return false; }
    const auto current = epic_options::Read(Load(settings).utf8, account);
    const bool changed = Change(settings, account, record && current == record->after ? record->before : epic_options::TakeFlag(current));
    if (changed) fs::remove(place.record, ec); else why = kCannotWrite;
    if (wasOpen && reopen) OpenLauncher(place.launcher);
    return changed;
}

EpicPlan BeginEpicLaunch(bool epic, bool offline, bool automatic, std::string& notice) {
    StopWorker();
    std::string why;
    EpicPlace place;
    bool closed = false;
    plan = EpicPlan::Normal;
    if (epic && offline) {
        const bool found = FindEpic(place, why);
        const bool off = found && epic_options::WithoutAntiCheat(epic_options::Read(Load(place.settings).utf8, place.account));
        if (!off) plan = automatic && found && EpicAntiCheatOff(place, closed, why) ? EpicPlan::Restarted : EpicPlan::Pick;
        if (automatic && plan == EpicPlan::Pick) notice = why;
    } else if (Recorded()) {
        if (!PutBack(!epic, why)) notice = why + " Rocket League still starts without the anti-cheat in Epic, so online matches won't work.";
        else if (epic) plan = EpicPlan::Restarted;
    } else if (static bool told = false; epic && !told && EpicAntiCheatIsOff()) {
        told = true;
        notice = "Epic starts Rocket League without its anti-cheat (-noeac), so online matches won't work. You can turn it back on in the Unreal Engine tab.";
    }
    return plan;
}
void EndEpicLaunch(bool started) { Watch(started ? kForGame : 0); }
EpicPlan LastEpicPlan() { return plan; }
void ResumeEpicAntiCheat() { Watch(0); }

void LeaveEpicAntiCheat(bool gameRunning) {
    StopWorker();
    if (!Recorded()) return;
    std::string why;
    if (!gameRunning) { PutBack(true, why); return; }
    wchar_t path[32768]{};
    if (!GetModuleFileNameW(nullptr, path, 32768)) return;
    std::wstring command = L"\"" + std::wstring(path) + L"\" " + kPutBack + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    if (CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, fs::path(path).parent_path().c_str(), &startup, &process)) {
        CloseHandle(process.hThread); CloseHandle(process.hProcess);
    }
}

bool RunEpicPutBack(const wchar_t* commandLine) {
    const wchar_t* found = commandLine ? wcsstr(commandLine, kPutBack) : nullptr;
    if (!found) return false;
    if (const HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(found + wcslen(kPutBack), nullptr, 10))) {
        WaitForSingleObject(parent, 120000); CloseHandle(parent);
    }
    // An open RocketSwap takes care of it itself.
    const auto cancel = [] {
        const HANDLE open = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\RocketSwapRS.Application.SingleInstance");
        if (open) CloseHandle(open);
        return open != nullptr || !Recorded();
    };
    std::string why;
    if (WaitForGame(kAfterGame, cancel)) PutBack(true, why);
    return true;
}

bool EpicAntiCheatIsOff() {
    if (busy || (watching && Recorded())) return false;
    EpicPlace place; std::string why;
    return FindEpic(place, why) && epic_options::WithoutAntiCheat(epic_options::Read(Load(place.settings).utf8, place.account));
}
void TurnEpicAntiCheatOn() {
    StopWorker();
    std::lock_guard lock(mutex);
    busy = true;
    worker = std::thread([] { PutBackAndTell(); busy = false; });
}
bool EpicAntiCheatBusy() { return busy; }
std::pair<bool, std::string> TakeEpicNews() { std::lock_guard lock(newsMutex); return std::exchange(news, {}); }
}  // namespace rs::backend
