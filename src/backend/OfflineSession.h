#pragma once
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// UE3 Ray Marched: one game session with RocketSwap's graphics layer.
// The layer waits next to the game under its own name. It only becomes d3d11.dll once the
// game is seen starting without the anti-cheat, and it parks itself again as soon as the
// game has loaded it. So it is never in the way of a normal start.
namespace rs::offline {
namespace fs = std::filesystem;
inline constexpr wchar_t kLive[] = L"d3d11.dll";
inline constexpr wchar_t kParked[] = L"RocketSwap.OfflineGraphics.dll";
inline constexpr char kMark[] = "RocketSwap Offline Graphics 1";

enum class State {
    Off,        // no session
    Stopped,    // the game closed before its first pictures with the layer
    Waiting,    // ready, the game has not started yet
    Starting,   // the game starts, the layer is in place
    Running,    // the game uses the layer
    AntiCheat,  // the game started with the anti-cheat, so nothing was added
    NotLoaded,  // the game started without using the layer
    Late,       // the game was not started in time
    Failed,     // a file could not be moved
};
struct Seen { bool game = false; bool antiCheat = false; bool starting = false; };  // starting: the layer waits for the first pictures

inline bool Ours(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), {});
    return bytes.find(kMark) != std::string::npos;
}

// The layer's settings with another compare key. Everything else in it stays.
inline std::string WithKey(const std::string& settings, int key) {
    std::string result;
    for (size_t from = 0; from < settings.size();) {
        const size_t end = std::min(settings.find('\n', from), settings.size());
        if (settings.compare(from, 4, "key=") != 0) result.append(settings, from, end - from) += '\n';
        from = end + 1;
    }
    return result + "key=" + std::to_string(key) + '\n';
}

// Takes the layer out of the game folder. False when something of ours is still there as d3d11.dll.
inline bool Remove(const fs::path& folder) {
    std::error_code ec;
    fs::remove(folder / kParked, ec);  // still in use while the game runs, harmless under this name
    const auto live = folder / kLive;
    if (!fs::exists(live, ec) || !Ours(live)) return true;
    return MoveFileExW(live.c_str(), (folder / kParked).c_str(), MOVEFILE_REPLACE_EXISTING) &&
           (fs::remove(folder / kParked, ec), true);
}

class Session {
public:
    Session(fs::path folder, unsigned long long now, unsigned long long patience = 170000)
        : folder_(std::move(folder)), since_(now), patience_(patience) {}

    State Step(const Seen& seen, unsigned long long now) {
        std::error_code ec;
        const auto live = folder_ / kLive, parked = folder_ / kParked;
        switch (state_) {
            case State::Waiting:
                if (seen.antiCheat) return End(State::AntiCheat);
                if (seen.game) {
                    if (fs::exists(live, ec) || !MoveFileExW(parked.c_str(), live.c_str(), 0)) return End(State::Failed);
                    since_ = now;
                    return state_ = State::Starting;
                }
                return now - since_ >= patience_ ? End(State::Late) : state_;
            case State::Starting:
                if (seen.antiCheat) return End(State::AntiCheat);
                if (!fs::exists(live, ec) && fs::exists(parked, ec)) return state_ = State::Running;
                return !seen.game || now - since_ >= 60000 ? End(State::NotLoaded) : state_;
            case State::Running:
                return seen.game ? state_ : End(seen.starting ? State::Stopped : State::Off);
            default: return state_;
        }
    }
    State Current() const { return state_; }
    bool Over() const { return state_ != State::Waiting && state_ != State::Starting && state_ != State::Running; }

private:
    State End(State state) { Remove(folder_); return state_ = state; }
    fs::path folder_;
    unsigned long long since_, patience_;
    State state_ = State::Waiting;
};
}  // namespace rs::offline
