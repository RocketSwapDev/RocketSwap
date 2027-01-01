// Shows the current song over Rocket League in a separate click-through window.
// It never touches the game: no files, no memory. While the player is
// moving the card it takes the clicks on itself; every other click goes to the game.
#pragma once

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>

#include <windows.h>

#include "app/SpotifyOverlaySettings.h"

namespace rs::app {

class SpotifyOverlay {
public:
    static SpotifyOverlay& Instance();
    ~SpotifyOverlay() { Shutdown(); }

    void Initialize(const std::filesystem::path& assets);
    void Tick();  // saves changed settings once they settle
    void Shutdown();

    SpotifyOverlaySettings Settings() const;
    void Apply(const SpotifyOverlaySettings& settings);

    // Brings Rocket League to the front and lets the player drag and resize the
    // card there until Done. False when the game has no window.
    bool StartEditing();
    void StopEditing();
    bool Editing() const;
    const std::filesystem::path& Fonts() const { return fonts_; }

private:
    SpotifyOverlay() = default;
    void Run();
    void Save();
    void StopThread();
    void StartThread();

    std::filesystem::path fonts_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    SpotifyOverlaySettings settings_;
    std::thread thread_;
    bool stopping_ = false;
    bool editing_ = false;
    bool unsaved_ = false;
    std::chrono::steady_clock::time_point changedAt_{};
};

}  // namespace rs::app
