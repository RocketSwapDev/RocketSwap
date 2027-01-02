// Checks how RocketSwap switches the anti-cheat off and on again in Epic's launch options.
// Uses a pretend Epic Games Launcher in a temporary folder, never the real one.
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "backend/EpicAntiCheat.h"
#include "backend/EpicLaunchOptions.h"

namespace fs = std::filesystem;
using namespace rs::epic_options;

static void Check(bool ok, const char* what) { if (!ok) { std::printf("FAILED: %s\n", what); std::exit(1); } }
static std::string Get(const fs::path& file) { std::ifstream in(file, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static void Put(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }
static std::string Swap(std::string text, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) text.replace(at, from.size(), to);
    return text;
}

static const std::string kOne(32, 'a'), kTwo(32, 'b'), kThree(32, 'c');
static const std::string kKey = kGame;

static std::string File(const std::string& lines) {
    return "[Launcher]\nWindow=1\n\n[" + kOne + "_Settings]\n" + kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-other\n\n[" +
           kTwo + "_General]\nA=B=C\n\n[" + kTwo + "_Settings]\nfn:item:Fortnite_AdditionalCommands=-x\n" + lines + "\n[After]\nX=1\n\n";
}

static void Texts() {
    struct Case { const char* name; std::string before; std::string after; };
    const Case cases[] = {
        {"no launch options yet", "", kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-noeac\n"},
        {"own options stay", kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-nomovie -windowed\n",
         kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-noeac -nomovie -windowed\n"},
        {"quoted options stay", kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=\"\\\"-log=C:/a b\\\" -x\"\n",
         kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=\"-noeac \\\"-log=C:/a b\\\" -x\"\n"},
        {"switched off options are not used", kKey + "AdditionalCommandsEnabled=False\n" + kKey + "AdditionalCommands=-nomovie\n",
         kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-noeac\n"},
        {"empty options", kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=\n",
         kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-noeac\n"},
    };
    for (const bool windows : {false, true}) for (const auto& test : cases) {
        const auto lines = [&](const std::string& text) { return windows ? Swap(text, "\n", "\r\n") : text; };
        const auto before = lines(File(test.before)), after = lines(File(test.after));
        const auto options = Read(before, kTwo);
        Check(!WithoutAntiCheat(options), test.name);
        Check(Write(before, kTwo, AddFlag(options)) == after, test.name);
        Check(WithoutAntiCheat(Read(after, kTwo)) && AddFlag(Read(after, kTwo)) == Read(after, kTwo), test.name);
        Check(Write(after, kTwo, options) == before, test.name);
    }
    // An account without settings, and an empty file.
    for (const std::string& text : {File(""), std::string{}}) {
        const auto with = Write(text, kThree, AddFlag(Read(text, kThree)));
        Check(WithoutAntiCheat(Read(with, kThree)) && !WithoutAntiCheat(Read(with, kOne)), "a new section for the account");
        Check(Write(with, kThree, {}) == text, "and gone again");
        Check(Write(text, kThree, {}) == text, "nothing to take away");
    }
    const auto take = [](const char* text) { return TakeFlag({"True", text}).commands.value_or("none"); };
    Check(take("-noeac") == "none" && take("\"-noeac\"") == "none", "only -noeac");
    Check(take("-a -NoEAC -b") == "-a -b" && take("-a -noeac") == "-a" && take("-noeac -a -noeac") == "-a", "-noeac anywhere");
    Check(take("-noeacs -x-noeac") == "-noeacs -x-noeac", "other options stay");
    Check(!WithoutAntiCheat({"False", "-noeac"}) && !WithoutAntiCheat({"True", "-noeacs"}) && !WithoutAntiCheat({std::nullopt, "-noeac"}), "not in use");
}

// ---------------------------------------------------------------- the pretend launcher
static fs::path Self() { wchar_t path[32768]{}; GetModuleFileNameW(nullptr, path, 32768); return path; }
static void Log(const fs::path& folder, const std::string& line) { std::ofstream(folder / L"log.txt", std::ios::app) << line << '\n'; }
static std::wstring Parent() {
    std::wstring name; DWORD parent = 0;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
        if (entry.th32ProcessID == GetCurrentProcessId()) parent = entry.th32ParentProcessID;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
        if (entry.th32ProcessID == parent) name = entry.szExeFile;
    CloseHandle(snapshot);
    return name;
}
static int Launcher(const wchar_t* arguments) {
    const auto folder = Self().parent_path();
    Log(folder, _wcsicmp(Parent().c_str(), L"explorer.exe") == 0 ? "by Explorer" : "by RocketSwap");
    const auto file = folder / L"settings.ini";
    const auto memory = Get(file);
    Log(folder, std::string("open") + (wcsstr(arguments, L"-silent") ? " silent" : ""));
    STARTUPINFOW startup{sizeof(startup)}; PROCESS_INFORMATION process{};
    CreateProcessW((folder / L"EpicWebHelper.exe").c_str(), nullptr, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    // Like Epic, it writes its settings from memory, so changes made while it is open are lost.
    for (int i = 0; i < 600; ++i) {
        Sleep(50);
        Put(folder / L"settings.tmp", memory);
        MoveFileExW((folder / L"settings.tmp").c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    return 0;
}
static int Count(const fs::path& folder, const char* line) {
    int count = 0; std::ifstream in(folder / L"log.txt");
    for (std::string text; std::getline(in, text);) count += text == line;
    return count;
}
static bool Within(const auto& done) { for (int i = 0; i < 100; ++i) { if (done()) return true; Sleep(50); } return false; }
static bool Free(const fs::path& exe) {  // a running program cannot be opened for writing
    const HANDLE file = CreateFileW(exe.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file); return true;
}

static void Restarts() {
    const fs::path root = fs::temp_directory_path() / (L"rs-epic-test-" + std::to_wstring(GetCurrentProcessId()));
    const auto folder = root / L"Portal/Binaries/Win64";
    fs::create_directories(folder);
    const rs::backend::EpicPlace place{folder / L"settings.ini", folder / L"EpicGamesLauncher.exe", root / L"state/record.json", kTwo};
    const auto helper = folder / L"EpicWebHelper.exe";
    fs::copy_file(Self(), place.launcher); fs::copy_file(Self(), helper);
    const auto open = [&] {
        const int before = Count(folder, "open");
        ShellExecuteW(nullptr, L"open", place.launcher.c_str(), nullptr, nullptr, SW_HIDE);
        Check(Within([&] { return Count(folder, "open") > before && !Free(helper); }), "the pretend launcher opens");
    };
    const auto original = File(kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-nomovie\n");
    std::string why; bool closed = false;
    const auto off = [&] { return WithoutAntiCheat(Read(Get(place.settings), kTwo)); };

    // Epic is open: closed, changed, and it stays changed.
    Put(place.settings, original); open();
    Check(rs::backend::EpicAntiCheatOff(place, closed, why) && closed && off(), "switched off");
    Check(Free(place.launcher) && Free(helper), "Epic and its web pages are closed");
    Check(fs::exists(place.record), "and RocketSwap remembers it");
    closed = false; open();
    Check(rs::backend::EpicAntiCheatOff(place, closed, why) && !closed && !Free(place.launcher), "already off: Epic stays open");
    // Put back after the game, and Epic opens in the tray.
    Check(rs::backend::EpicAntiCheatOn(place, true, why) && Get(place.settings) == original, "exactly as before");
    Check(!fs::exists(place.record) && Within([&] { return Count(folder, "open silent") == 1; }), "Epic is back in the tray");
    std::printf("Epic was opened %s\n", Count(folder, "by Explorer") ? "through Windows Explorer" : "by RocketSwap itself");
    Check(rs::backend::EpicAntiCheatOn(place, true, why) && !Free(place.launcher) && Count(folder, "open silent") == 1, "nothing to do: Epic stays open");

    // The player changed the options while playing.
    Check(rs::backend::EpicAntiCheatOff(place, closed, why), "off again");
    Put(place.settings, Swap(Get(place.settings), "-noeac -nomovie", "-noeac -nomovie -extra"));
    Check(rs::backend::EpicAntiCheatOn(place, false, why) && Read(Get(place.settings), kTwo).commands == "-nomovie -extra", "the player's change stays");
    Check(Free(place.launcher), "Epic was closed and stays closed");

    // -noeac from the player, without a note from RocketSwap.
    Put(place.settings, File(kKey + "AdditionalCommandsEnabled=True\n" + kKey + "AdditionalCommands=-noeac\n"));
    Check(rs::backend::EpicAntiCheatOff(place, closed, why) && !fs::exists(place.record), "the player's own -noeac is not RocketSwap's");
    Check(rs::backend::EpicAntiCheatOn(place, true, why) && Get(place.settings) == File(""), "the button takes it out");

    // Names that need UTF-16.
    const auto wide = [](const std::string& text) { std::string out = "\xff\xfe"; for (char c : text) { out += c; out += '\0'; } return out; };
    Put(place.settings, wide(original));
    Check(rs::backend::EpicAntiCheatOff(place, closed, why) && Get(place.settings) == wide(Write(original, kTwo, AddFlag(Read(original, kTwo)))), "UTF-16 off");
    Check(rs::backend::EpicAntiCheatOn(place, true, why) && Get(place.settings) == wide(original), "UTF-16 as before");

    // Not writable: nothing changes, and Epic opens again.
    Put(place.settings, original); open();
    const int silent = Count(folder, "open silent");
    SetFileAttributesW(place.settings.c_str(), FILE_ATTRIBUTE_READONLY);
    Check(!rs::backend::EpicAntiCheatOff(place, closed, why) && !why.empty() && !fs::exists(place.record), "a write-protected file");
    Check(Within([&] { return Count(folder, "open silent") == silent + 1; }), "Epic is open again");
    SetFileAttributesW(place.settings.c_str(), FILE_ATTRIBUTE_NORMAL);
    Check(Get(place.settings) == original, "and the file is as before");
    Check(rs::backend::EpicAntiCheatOff(place, closed, why), "closes the pretend launcher");
    Check(Within([&] { std::error_code ec; fs::remove_all(root, ec); return !fs::exists(root, ec); }), "the test folder is gone");
}

int wmain() {
    if (Self().filename() == L"EpicGamesLauncher.exe") return Launcher(GetCommandLineW());
    if (Self().filename() == L"EpicWebHelper.exe") { Sleep(30000); return 0; }
    Texts();
    Restarts();
    std::puts("Epic anti-cheat contracts passed");
    return 0;
}
