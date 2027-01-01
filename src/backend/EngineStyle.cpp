#include "backend/EngineStyle.h"
#include "backend/HelperLaunchError.h"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
namespace rs::backend { namespace {
using Json = nlohmann::json;
constexpr DWORD kPrepareTimeoutMs = 600000;  // the first launch reads every arena
std::filesystem::path Folder() {
    wchar_t local[32768]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768))
        throw std::runtime_error("Your settings folder is unavailable.");
    return std::filesystem::path(local) / L"RocketSwapRS/EngineStyle";
}
std::wstring Quote(const std::filesystem::path& p) { return L"\"" + p.wstring() + L"\""; }
std::pair<bool, std::string> Run(const std::filesystem::path& assets, const std::filesystem::path& game, bool restore) try {
    const auto folder = Folder();
    if (restore && !std::filesystem::exists(folder / L"session.json")) return {true, ""};
    const auto helper = assets / L"tools/native-avatar/runtime/RocketSwap.NativeAvatar/RocketSwap.NativeAvatar.exe";
    if (!std::filesystem::is_regular_file(helper)) return {false, "The UE6 Style helper is missing. Repair RocketSwap."};
    std::filesystem::create_directories(folder);
    const auto result = folder / (L"result-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".json");
    std::wstring command = Quote(helper) + L" --engine-style --state " + Quote(folder) + L" --result " + Quote(result);
    if (restore) command += L" --restore";
    else command += L" --game " + Quote(game) + L" --config " + Quote(folder / L"settings.json") +
        L" --keys " + Quote(assets / L"tools/custom-textures/keys.txt") + L" --parent " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        helper.parent_path().c_str(), &startup, &process)) return {false, HelperLaunchError(GetLastError())};
    const auto wait = WaitForSingleObject(process.hProcess, kPrepareTimeoutMs); DWORD exit = 1;
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &exit);
    else { TerminateProcess(process.hProcess, 124); WaitForSingleObject(process.hProcess, 5000); }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    if (wait != WAIT_OBJECT_0) return {false, "UE6 Style timed out. Your recovery files were kept."};
    Json value; std::ifstream(result) >> value;
    std::error_code ec; std::filesystem::remove(result, ec);
    return {exit == 0 && value.value("success", false), value.value("message", std::string("UE6 Style failed."))};
} catch (const std::exception& e) { return {false, e.what()}; }
}
EngineStyleSettings LoadEngineStyle() {
    EngineStyleSettings settings;
    try {
        Json value; std::ifstream(Folder() / L"settings.json") >> value;
        settings.enabled = value.value("enabled", false);
        settings.grass = value.value("grass", true);
        settings.colors = value.value("colors", true);
        settings.height = std::clamp(value.value("height", settings.height), 8, 40);
        settings.askGraphics = value.value("askGraphics", true);
    } catch (...) {}
    return settings;
}
bool SaveEngineStyle(const EngineStyleSettings& settings, std::string& error) try {
    const auto folder = Folder(); std::filesystem::create_directories(folder);
    const auto temp = folder / L"settings.tmp"; const auto path = folder / L"settings.json";
    std::ofstream out(temp);
    out << Json{{"version", 1}, {"enabled", settings.enabled}, {"grass", settings.grass}, {"colors", settings.colors},
                {"height", settings.height}, {"askGraphics", settings.askGraphics}}.dump(2);
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "UE6 Style settings could not be saved."; return false;
    }
    return true;
} catch (...) { error = "UE6 Style settings could not be saved."; return false; }
std::pair<bool, std::string> PrepareEngineStyle(const std::filesystem::path& game, const std::filesystem::path& assets) {
    const auto settings = LoadEngineStyle();
    if (!settings.enabled || (!settings.grass && !settings.colors)) return {true, ""};
    return Run(assets, game, false);
}
std::pair<bool, std::string> RestoreEngineStyle(const std::filesystem::path& assets) { return Run(assets, {}, true); }
std::filesystem::path GraphicsSettingsFile() {
    PWSTR docs = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)))
        throw std::runtime_error("Windows could not locate Documents.");
    std::filesystem::path path(docs);
    CoTaskMemFree(docs);
    return path / L"My Games/Rocket League/TAGame/Config/TASystemSettings.ini";
}
graphics::EngineSwitch SyncEngineGraphics(bool gameRunning) {
    static std::mutex mutex;  // the page, the launch and the clean-up after a game can all ask
    std::lock_guard lock(mutex);
    return graphics::SwitchEngine(GraphicsSettingsFile(), Folder() / L"graphics.json", LoadEngineStyle().enabled, gameRunning);
}
}
