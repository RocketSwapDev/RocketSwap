#pragma once
#include <filesystem>
#include <string>
#include <utility>

// UE3 Ray Marched from Epic: Epic only starts Rocket League without its anti-cheat when -noeac is in
// the game's launch options. RocketSwap adds it before such a start and takes it out again after
// the game closes. Epic reads its settings when it opens, so it restarts both times.
namespace rs::backend {
struct EpicPlace {
    std::filesystem::path settings;   // Epic's GameUserSettings.ini
    std::filesystem::path launcher;   // EpicGamesLauncher.exe
    std::filesystem::path record;     // what RocketSwap changed, until it is put back
    std::string account;              // the signed-in Epic account
};
// Where things are on this PC. why says what is missing.
bool FindEpic(EpicPlace& place, std::string& why);
// Each returns false with why when Epic could not be changed; Epic's settings are then as before.
bool EpicAntiCheatOff(const EpicPlace& place, bool& closed, std::string& why);
// reopen starts Epic again in the tray when it was open.
bool EpicAntiCheatOn(const EpicPlace& place, bool reopen, std::string& why);

// Opens a program or link the way a click on the desktop does. RocketSwap runs as administrator, and
// Epic and every game started from it would too. False when Windows Explorer isn't there to do it.
bool OpenAsPlayer(const std::wstring& file, const std::wstring& arguments = {});

enum class EpicPlan { Normal, Restarted, Pick };  // Pick: the player chooses "Launch without Anti-Cheat" in Epic
// For one launch. Call EndEpicLaunch when it is over, also when it failed.
EpicPlan BeginEpicLaunch(bool epic, bool offline, bool automatic, std::string& notice);
void EndEpicLaunch(bool started);
EpicPlan LastEpicPlan();
// A start of RocketSwap: finishes what an earlier one could not.
void ResumeEpicAntiCheat();
// RocketSwap closes. While the game still runs, a second RocketSwap process without a window waits for it.
void LeaveEpicAntiCheat(bool gameRunning);
bool RunEpicPutBack(const wchar_t* commandLine);
// -noeac is in Epic's launch options and nothing is going to take it out.
bool EpicAntiCheatIsOff();
// The player's button for that. Works in the background.
void TurnEpicAntiCheatOn();
bool EpicAntiCheatBusy();
// What happened in the background since the last call. The text is empty when nothing did.
std::pair<bool, std::string> TakeEpicNews();
}  // namespace rs::backend
