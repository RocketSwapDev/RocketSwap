#include "backend/EngineStyle.h"
#include "backend/HelperLaunchError.h"
#include "backend/OfflineGraphics.h"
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
void ReportProgress(const std::filesystem::path& file, const std::function<void(float)>& progress) {
    int done = 0, total = 0;
    std::ifstream in(file);
    if (in >> done >> total && total > 0) progress(std::clamp(static_cast<float>(done) / total, 0.0f, 1.0f));
}
std::pair<bool, std::string> Run(const std::filesystem::path& assets, const std::filesystem::path& game, bool restore,
                                 const std::function<void(float)>& progress = {}) try {
    const auto folder = Folder();
    if (restore && !std::filesystem::exists(folder / L"session.json")) return {true, ""};
    const auto helper = assets / L"tools/native-avatar/runtime/RocketSwap.NativeAvatar/RocketSwap.NativeAvatar.exe";
    if (!std::filesystem::is_regular_file(helper)) return {false, "The UE3 Style helper is missing. Repair RocketSwap."};
    std::filesystem::create_directories(folder);
    const auto result = folder / (L"result-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".json");
    const auto steps = folder / L"progress.txt"; std::error_code stale; std::filesystem::remove(steps, stale);
    std::wstring command = Quote(helper) + L" --engine-style --state " + Quote(folder) + L" --result " + Quote(result);
    if (restore) command += L" --restore";
    else command += L" --game " + Quote(game) + L" --config " + Quote(folder / L"settings.json") +
        L" --keys " + Quote(assets / L"tools/custom-textures/keys.txt") + L" --parent " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        helper.parent_path().c_str(), &startup, &process)) return {false, HelperLaunchError(GetLastError())};
    const auto started = GetTickCount64(); DWORD wait = WAIT_TIMEOUT, exit = 1;
    while (wait == WAIT_TIMEOUT && GetTickCount64() - started < kPrepareTimeoutMs) {
        wait = WaitForSingleObject(process.hProcess, 200);
        if (progress) ReportProgress(steps, progress);
    }
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &exit);
    else { TerminateProcess(process.hProcess, 124); WaitForSingleObject(process.hProcess, 5000); }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    if (wait != WAIT_OBJECT_0) return {false, "UE3 Style timed out. Your recovery files were kept."};
    Json value; std::ifstream(result) >> value;
    std::error_code ec; std::filesystem::remove(result, ec); std::filesystem::remove(steps, ec);
    return {exit == 0 && value.value("success", false), value.value("message", std::string("UE3 Style failed."))};
} catch (const std::exception& e) { return {false, e.what()}; }
}
EngineStyleSettings LoadEngineStyle() {
    EngineStyleSettings settings;
    try {
        Json value; std::ifstream(Folder() / L"settings.json") >> value;
        settings.enabled = value.value("enabled", false);
        settings.grass = value.value("grass", true);
        settings.colors = value.value("colors", true);
        settings.height = std::clamp(value.value("grassHeight", settings.height), 8, 40);
        settings.askGraphics = value.value("askGraphics", true);
        settings.offline = value.value("offline", false);
        settings.offlineQuality = std::clamp(value.value("offlineQuality", 1), 0, 2);
        settings.rays = value.value("rayTracing", false);
        settings.rayQuality = std::clamp(value.value("rayTracingQuality", 0), 0, 1);
        settings.upscale = std::clamp(value.value("upscalingMode", 0), 0, 5);
        settings.upscaler = std::clamp(value.value("upscaler", 0), 0, 1);
        settings.epicAuto = value.value("epicAuto", true);
        if (const int key = value.value("compareKey", settings.compareKey); key > 0 && key < 255) settings.compareKey = key;
    } catch (...) {}
    return settings;
}
bool SaveEngineStyle(const EngineStyleSettings& settings, std::string& error) try {
    const auto folder = Folder(); std::filesystem::create_directories(folder);
    const auto temp = folder / L"settings.tmp"; const auto path = folder / L"settings.json";
    std::ofstream out(temp);
    out << Json{{"version", 1}, {"enabled", settings.enabled}, {"grass", settings.grass}, {"colors", settings.colors},
                {"grassHeight", settings.height}, {"askGraphics", settings.askGraphics},
                {"offline", settings.offline}, {"offlineQuality", settings.offlineQuality},
                {"rayTracing", settings.rays}, {"rayTracingQuality", settings.rayQuality}, {"upscalingMode", settings.upscale},
                {"upscaler", settings.upscaler}, {"epicAuto", settings.epicAuto}, {"compareKey", settings.compareKey}}.dump(2);
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "UE3 Style settings could not be saved."; return false;
    }
    return true;
} catch (...) { error = "UE3 Style settings could not be saved."; return false; }
std::pair<bool, std::string> PrepareEngineStyle(const std::filesystem::path& game, const std::filesystem::path& assets,
                                                const std::function<void(float)>& progress) {
    const auto settings = LoadEngineStyle();
    if (!settings.enabled || (!settings.grass && !settings.colors)) return {true, ""};
    return Run(assets, game, false, progress);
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
static std::mutex graphicsMutex;  // the page, the launch and the clean-up after a game can all ask
bool LowerRenderScale(int upscale, std::string& error) try {
    std::lock_guard lock(graphicsMutex);
    graphics::LowerScale(GraphicsSettingsFile(), Folder() / L"render-scale.json", kUpscalePercent[std::clamp(upscale, 0, 5)]);
    return true;
} catch (const std::exception& e) { error = e.what(); return false; }
void RestoreRenderScale() {
    std::lock_guard lock(graphicsMutex);
    graphics::RestoreScale(GraphicsSettingsFile(), Folder() / L"render-scale.json");
}
graphics::EngineSwitch SyncEngineGraphics(bool gameRunning) {
    // The next start of the game still needs the smaller picture.
    if (!gameRunning && OfflineGraphicsState() != offline::State::Waiting) RestoreRenderScale();
    std::lock_guard lock(graphicsMutex);
    return graphics::SwitchEngine(GraphicsSettingsFile(), Folder() / L"graphics.json", LoadEngineStyle().enabled, gameRunning);
}
}
