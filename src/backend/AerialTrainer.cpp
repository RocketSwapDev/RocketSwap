#include "backend/AerialTrainer.h"
#include "backend/HelperLaunchError.h"
#include <windows.h>
#include <fstream>
#include <nlohmann/json.hpp>
namespace rs::backend { namespace {
using Json = nlohmann::json;
std::filesystem::path Folder() {
    wchar_t local[32768]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768))
        throw std::runtime_error("Your settings folder is unavailable.");
    return std::filesystem::path(local) / L"RocketSwapRS/AerialTrainer";
}
std::wstring Quote(const std::filesystem::path& p) { return L"\"" + p.wstring() + L"\""; }
bool ValidDifficulty(const std::string& value) { return value == "easy" || value == "medium" || value == "hard"; }
bool ValidBody(const std::string& value) { return value == "octane" || value == "fennec" || value == "dominus"; }
std::pair<bool, std::string> Run(const std::filesystem::path& assets, const std::filesystem::path& game, bool restore) try {
    const auto folder = Folder();
    if (restore && !std::filesystem::exists(folder / L"session.json")) return {true, ""};
    const auto helper = assets / L"tools/native-avatar/runtime/RocketSwap.NativeAvatar/RocketSwap.NativeAvatar.exe";
    if (!std::filesystem::is_regular_file(helper)) return {false, "The aerial trainer helper is missing. Repair RocketSwap."};
    std::filesystem::create_directories(folder);
    const auto result = folder / (L"result-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".json");
    std::wstring command = Quote(helper) + L" --aerial-trainer --state " + Quote(folder) + L" --result " + Quote(result);
    if (restore) command += L" --restore";
    else command += L" --game " + Quote(game) + L" --config " + Quote(folder / L"settings.json") +
        L" --keys " + Quote(assets / L"tools/custom-textures/keys.txt") + L" --parent " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    if (!CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        helper.parent_path().c_str(), &startup, &process)) return {false, HelperLaunchError(GetLastError())};
    // The first build for a game version takes about 20 seconds; later launches reuse it.
    const auto wait = WaitForSingleObject(process.hProcess, 180000); DWORD exit = 1;
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &exit);
    else { TerminateProcess(process.hProcess, 124); WaitForSingleObject(process.hProcess, 5000); }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    if (wait != WAIT_OBJECT_0) return {false, "Aerial trainer preparation timed out. Your recovery files were kept."};
    Json value; std::ifstream(result) >> value;
    std::error_code ec; std::filesystem::remove(result, ec);
    return {exit == 0 && value.value("success", false), value.value("message", std::string("Aerial trainer preparation failed."))};
} catch (const std::exception& e) { return {false, e.what()}; }
}
AerialTrainerSettings LoadAerialTrainer() {
    AerialTrainerSettings settings;
    try {
        Json value; std::ifstream(Folder() / L"settings.json") >> value;
        settings.enabled = value.value("enabled", false);
        const auto difficulty = value.value("difficulty", std::string("hard"));
        if (ValidDifficulty(difficulty)) settings.difficulty = difficulty;
        const auto body = value.value("ghostBody", std::string("octane"));
        if (ValidBody(body)) settings.ghostBody = body;
        settings.hitboxes = value.value("hitboxes", true);
    } catch (...) {}
    return settings;
}
bool SaveAerialTrainer(const AerialTrainerSettings& settings, std::string& error) try {
    if (!ValidDifficulty(settings.difficulty)) { error = "Choose a difficulty."; return false; }
    if (!ValidBody(settings.ghostBody)) { error = "Choose a ghost car."; return false; }
    const auto folder = Folder(); std::filesystem::create_directories(folder);
    const auto temp = folder / L"settings.tmp"; const auto path = folder / L"settings.json";
    std::ofstream out(temp);
    out << Json{{"version", 1}, {"enabled", settings.enabled}, {"difficulty", settings.difficulty},
                {"ghostBody", settings.ghostBody}, {"hitboxes", settings.hitboxes}}.dump(2);
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "Aerial trainer settings could not be saved."; return false;
    }
    return true;
} catch (...) { error = "Aerial trainer settings could not be saved."; return false; }
std::pair<bool, std::string> PrepareAerialTrainer(const std::filesystem::path& game, const std::filesystem::path& assets) {
    if (!LoadAerialTrainer().enabled) return {true, ""};
    return Run(assets, game, false);
}
std::pair<bool, std::string> RestoreAerialTrainer(const std::filesystem::path& assets) { return Run(assets, {}, true); }
}
