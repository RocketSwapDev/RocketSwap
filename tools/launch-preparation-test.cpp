#include "backend/LaunchPreparation.h"
#include "backend/LaunchProgress.h"
#include "backend/LauncherSelection.h"
#include "backend/PreparedIntroCache.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <string>

// The bar only moves forward, follows real progress and learns this PC's times.
void LaunchProgressContract() {
    using namespace std::chrono_literals;
    using rs::backend::LaunchProgress;
    const auto folder = std::filesystem::temp_directory_path() / ("rs-launch-progress-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto history = folder / "launch-times.txt";
    const auto t = LaunchProgress::Clock::now();
    const auto close = [](float a, float b) { return std::abs(a - b) < 0.02f; };
    LaunchProgress progress;
    assert(!progress.Now(t).active);
    progress.Begin({{"one", 10.0}, {"two", 20.0}, {"three", 10.0}}, history, t);
    assert(progress.Now(t).text == "one" && close(progress.Now(t).fraction, 0.0f));
    assert(close(progress.Now(t + 5s).fraction, 0.125f));
    float last = 0.0f;
    for (int second = 0; second < 600; ++second) {  // a step that takes far longer than usual
        const float now = progress.Now(t + std::chrono::seconds(second)).fraction;
        assert(now >= last && now <= 0.25f + 1e-4f); last = now;
    }
    progress.Start("two", t + 600s);
    progress.Part(0.5f); assert(close(progress.Now(t + 601s).fraction, 0.5f));
    progress.Part(0.1f); assert(close(progress.Now(t + 601s).fraction, 0.5f));  // never backward
    progress.Start("unknown", t + 602s); assert(progress.Now(t + 602s).text == "two");
    progress.Start("three", t + 604s); assert(progress.Now(t + 604s).text == "three");
    progress.Start("one", t + 604s); assert(progress.Now(t + 604s).text == "three");
    progress.End(false, t + 605s); assert(!progress.Now(t + 605s).active && !std::filesystem::exists(history));

    progress.Begin({{"one", 10.0}, {"two", 20.0}, {"three", 10.0}}, history, t);
    progress.Start("two", t + 1s); progress.Start("three", t + 2s); progress.End(true, t + 10s);
    assert(std::filesystem::exists(history));
    progress.Begin({{"one", 10.0}, {"two", 20.0}, {"three", 10.0}, {"new", 10.0}}, history, t);
    progress.Start("three", t + 1s); assert(close(progress.Now(t + 1s).fraction, 2.0f / 20.0f));
    progress.End(true, t + 2s);
    { std::ofstream(history) << "not a number\n\n-5\tone\nnan\ttwo\n1e99\tthree\n"; }
    progress.Begin({{"one", 10.0}, {"two", 10.0}}, history, t);
    progress.Start("two", t); assert(close(progress.Now(t).fraction, 0.5f));
    progress.End(false, t);
    std::filesystem::remove_all(folder);
}

int main() {
    LaunchProgressContract();
    bool launched=false; int cleanup=0;
    auto ok=rs::backend::PrepareLaunch([]{return std::string{};},[]{return std::pair{true,std::string{}};},
        [&]{launched=true;return std::pair{true,std::string{}};},[&]{++cleanup;});
    assert(ok.first&&launched&&cleanup==0&&ok.second.empty());
    launched=false;
    auto skipped=rs::backend::PrepareLaunch([]{return std::string{"catalog warning"};},
        []{return std::pair{false,std::string{"item warning"}};},
        [&]{launched=true;return std::pair{true,std::string{}};},[&]{++cleanup;});
    assert(!skipped.first&&!launched&&cleanup==1&&skipped.second=="item warning");
    auto relayFail=rs::backend::PrepareLaunch([]{return std::string{"inventory connection failed"};},
        []{return std::pair{true,std::string{}};},
        [&]{launched=true;return std::pair{true,std::string{}};},[&]{++cleanup;});
    assert(!relayFail.first&&!launched&&cleanup==2&&relayFail.second=="inventory connection failed");
    launched=false;
    auto launchFail=rs::backend::PrepareLaunch([]{return std::string{};},[]{return std::pair{true,std::string{}};},
        [&]{return std::pair{false,std::string{"launcher failed"}};},[&]{++cleanup;});
    assert(!launchFail.first&&!launched&&cleanup==3);
    auto exception=rs::backend::PrepareLaunch([]()->std::string{throw std::runtime_error("test");},
        []{return std::pair{true,std::string{}};},[&]{launched=true;return std::pair{true,std::string{}};},[&]{++cleanup;});
    assert(!exception.first&&!launched&&cleanup==4);
    std::string events;
    auto primary=rs::backend::PrepareLaunch([]{return std::string{};},
        []{return std::pair{false,std::string{"primary save error [RS-S01]"}};},
        []{return std::pair{true,std::string{}};},
        [&]{events+="cleanup";throw std::runtime_error("secondary rollback");},
        [&](const std::string& reason){assert(reason.find("RS-S01")!=std::string::npos);events+="primary,";});
    assert(events=="primary,cleanup" && !primary.first && primary.second=="primary save error [RS-S01]");
    assert(!rs::backend::launchPreparing.load());

    // The launcher and game folder stay locked for the whole attempt: catalog,
    // item preparation, launch and rollback all run under the lock, and it is
    // released afterwards whether the attempt succeeded or failed.
    using rs::backend::LaunchSelectionLocked;
    assert(!LaunchSelectionLocked());
    int lockedSteps=0;
    const auto locked=[&]{ if(LaunchSelectionLocked()) ++lockedSteps; };
    auto held=rs::backend::PrepareLaunch([&]{locked();return std::string{};},
        [&]{locked();return std::pair{true,std::string{}};},
        [&]{locked();return std::pair{true,std::string{}};},[&]{locked();});
    assert(held.first && lockedSteps==3 && !LaunchSelectionLocked());
    lockedSteps=0;
    auto heldOnFailure=rs::backend::PrepareLaunch([&]{locked();return std::string{};},
        [&]{locked();return std::pair{true,std::string{}};},
        [&]{locked();return std::pair{false,std::string{"launcher failed"}};},[&]{locked();});
    assert(!heldOnFailure.first && lockedSteps==4 && !LaunchSelectionLocked());
    // A second attempt cannot start (or change the selection) while one runs.
    auto nested=rs::backend::PrepareLaunch([]{return std::string{};},
        [&]{
            const auto inner=rs::backend::PrepareLaunch([]{return std::string{};},
                []{return std::pair{true,std::string{}};},[]{return std::pair{true,std::string{}};},[]{});
            assert(!inner.first && inner.second=="A launch is already being prepared." && LaunchSelectionLocked());
            return std::pair{true,std::string{}};},
        []{return std::pair{true,std::string{}};},[]{});
    assert(nested.first && !LaunchSelectionLocked());

    // Launcher detection (Settings re-scans every few seconds) falls back to
    // another launcher only when no launch is being prepared.
    using rs::backend::ChooseLauncher; using rs::backend::LaunchPlatform; using rs::backend::PlatformStatus;
    const std::vector<PlatformStatus> steamGone{{LaunchPlatform::Epic, true, "E:/RL", "1"},
        {LaunchPlatform::Steam, false, "", ""}, {LaunchPlatform::Heroic, false, "", ""}};
    const std::vector<PlatformStatus> both{{LaunchPlatform::Epic, true, "E:/RL", "1"},
        {LaunchPlatform::Steam, true, "S:/RL", "1"}, {LaunchPlatform::Heroic, false, "", ""}};
    const std::vector<PlatformStatus> none{{LaunchPlatform::Epic, false, "", ""},
        {LaunchPlatform::Steam, false, "", ""}, {LaunchPlatform::Heroic, false, "", ""}};
    assert(ChooseLauncher(LaunchPlatform::Steam, both, false) == LaunchPlatform::Steam);
    assert(ChooseLauncher(LaunchPlatform::Steam, steamGone, false) == LaunchPlatform::Epic);
    assert(ChooseLauncher(LaunchPlatform::Steam, none, false) == LaunchPlatform::Steam);
    assert(ChooseLauncher(LaunchPlatform::Steam, steamGone, true) == LaunchPlatform::Steam);
    // A re-scan during preparation keeps the launcher the attempt started with.
    LaunchPlatform selected = LaunchPlatform::Steam;
    auto rescanned=rs::backend::PrepareLaunch([]{return std::string{};},
        [&]{selected=ChooseLauncher(selected, steamGone, LaunchSelectionLocked());
            return std::pair{true,std::string{}};},
        []{return std::pair{true,std::string{}};},[]{});
    assert(rescanned.first && selected == LaunchPlatform::Steam);
    // Once it ends, the next re-scan may fall back again.
    selected = ChooseLauncher(selected, steamGone, LaunchSelectionLocked());
    assert(selected == LaunchPlatform::Epic);

    // Issues 219 and 221: Rocket League downloads newer start-screen pictures
    // over branded ones. Recovery must accept that instead of blocking every launch.
    namespace fs = std::filesystem; using rs::backend::IntroCacheRecovery;
    const fs::path introRoot = fs::temp_directory_path() / ("rocketswap-intro-cache-" + std::to_string(GetCurrentProcessId()));
    const fs::path webCache = introRoot / "Cache" / "WebCache", live = webCache / "logo", backup = introRoot / "logo";
    fs::create_directories(webCache);
    const auto write = [](const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::trunc) << text; };
    // Like the real hash, an unreadable or missing file gives an empty value.
    const auto read = [](const fs::path& file) { std::string text; std::ifstream(file) >> text; return text; };
    const auto choose = [&] { return rs::backend::ChooseIntroCacheRecovery(live, backup, "original", "branded", read); };
    write(backup, "original");
    write(live, "branded"); assert(choose() == IntroCacheRecovery::Restore);
    write(live, "original"); assert(choose() == IntroCacheRecovery::Keep);
    write(live, "new-season"); assert(choose() == IntroCacheRecovery::Keep);
    write(live, ""); assert(choose() == IntroCacheRecovery::Blocked);
    fs::remove(live); assert(choose() == IntroCacheRecovery::Keep);
    write(live, "branded"); write(backup, "damaged"); assert(choose() == IntroCacheRecovery::Blocked);
    fs::remove(backup); assert(choose() == IntroCacheRecovery::Blocked);
    fs::remove_all(introRoot);
    std::puts("PASS: start-screen recovery keeps newer game files and still blocks on unreadable files or damaged backups");
    std::puts("PASS: launch preparation, rollback, the launcher/game-folder lock and lock-aware launcher detection");
}
