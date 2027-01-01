#include "backend/UnlimitedFlips.h"
#include "backend/HelperLaunchError.h"
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
namespace rs::backend { namespace {
using Json = nlohmann::json;
std::filesystem::path Folder() {
    wchar_t local[32768]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768))
        throw std::runtime_error("Your settings folder is unavailable.");
    return std::filesystem::path(local) / L"RocketSwapRS/UnlimitedFlips";
}
std::wstring Quote(const std::filesystem::path& p) { return L"\"" + p.wstring() + L"\""; }
template <std::size_t N>
bool Listed(const char* const (&choices)[N], const std::string& value) {
    return std::find(std::begin(choices), std::end(choices), value) != std::end(choices);
}
std::pair<bool, std::string> Run(const std::filesystem::path& assets, const std::filesystem::path& game, bool restore) try {
    const auto folder = Folder();
    if (restore && !std::filesystem::exists(folder / L"session.json")) return {true, ""};
    const auto helper = assets / L"tools/native-avatar/runtime/RocketSwap.NativeAvatar/RocketSwap.NativeAvatar.exe";
    if (!std::filesystem::is_regular_file(helper)) return {false, "The unlimited flips helper is missing. Repair RocketSwap."};
    std::filesystem::create_directories(folder);
    const auto result = folder / (L"result-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".json");
    std::wstring command = Quote(helper) + L" --unlimited-flips --state " + Quote(folder) + L" --result " + Quote(result);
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
    if (wait != WAIT_OBJECT_0) return {false, "Unlimited flips preparation timed out. Your recovery files were kept."};
    Json value; std::ifstream(result) >> value;
    std::error_code ec; std::filesystem::remove(result, ec);
    return {exit == 0 && value.value("success", false), value.value("message", std::string("Unlimited flips preparation failed."))};
} catch (const std::exception& e) { return {false, e.what()}; }
}
UnlimitedFlipsSettings LoadUnlimitedFlips() {
    UnlimitedFlipsSettings settings;
    try {
        Json value; std::ifstream(Folder() / L"settings.json") >> value;
        settings.enabled = value.value("enabled", false);
        const auto key = value.value("key", settings.key);
        if (Listed(kUnlimitedFlipsKeys, key)) settings.key = key;
        const auto button = value.value("button", settings.button);
        if (Listed(kUnlimitedFlipsButtons, button)) settings.button = button;
        settings.showText = value.value("showText", true);
    } catch (...) {}
    return settings;
}
bool SaveUnlimitedFlips(const UnlimitedFlipsSettings& settings, std::string& error) try {
    if (!Listed(kUnlimitedFlipsKeys, settings.key)) { error = "Choose a toggle key."; return false; }
    if (!Listed(kUnlimitedFlipsButtons, settings.button)) { error = "Choose a controller button."; return false; }
    const auto folder = Folder(); std::filesystem::create_directories(folder);
    const auto temp = folder / L"settings.tmp"; const auto path = folder / L"settings.json";
    std::ofstream out(temp);
    out << Json{{"version", 1}, {"enabled", settings.enabled}, {"key", settings.key}, {"button", settings.button},
                {"showText", settings.showText}}.dump(2);
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "Unlimited flips settings could not be saved."; return false;
    }
    return true;
} catch (...) { error = "Unlimited flips settings could not be saved."; return false; }
std::pair<bool, std::string> PrepareUnlimitedFlips(const std::filesystem::path& game, const std::filesystem::path& assets) {
    if (!LoadUnlimitedFlips().enabled) return {true, ""};
    return Run(assets, game, false);
}
std::pair<bool, std::string> RestoreUnlimitedFlips(const std::filesystem::path& assets) { return Run(assets, {}, true); }
}
