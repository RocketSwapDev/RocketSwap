#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace rs::backend {
// How far a launch is. Most steps can't say how much is left, so the bar uses
// how long each one took last time on this PC and slows down when one takes longer.
class LaunchProgress {
public:
    using Clock = std::chrono::steady_clock;
    struct Step { std::string text; double seconds; };  // usual time, until this PC has its own
    struct View { bool active = false; std::string text; float fraction = 0.0f; };

    void Begin(std::vector<Step> steps, std::filesystem::path history, Clock::time_point now = Clock::now()) {
        std::scoped_lock lock(mutex_);
        steps_ = std::move(steps); history_ = std::move(history); took_.assign(steps_.size(), 0.0);
        const auto known = Load(history_);
        for (auto& step : steps_)
            if (const auto found = known.find(step.text); found != known.end()) step.seconds = found->second;
        current_ = 0; part_ = -1.0f; shown_ = 0.0f; started_ = now; active_ = !steps_.empty();
    }
    // Starts a step from Begin. Steps before it are done, also skipped ones.
    void Start(const std::string& text, Clock::time_point now = Clock::now()) {
        std::scoped_lock lock(mutex_);
        if (!active_) return;
        for (size_t i = current_ + 1; i < steps_.size(); ++i)
            if (steps_[i].text == text) { Close(now); current_ = i; return; }
    }
    // The finished part of the current step, when it is known.
    void Part(float done) {
        std::scoped_lock lock(mutex_);
        part_ = std::clamp(done, 0.0f, 1.0f);
    }
    // Only a launch that worked says how long the steps take.
    void End(bool worked, Clock::time_point now = Clock::now()) {
        std::scoped_lock lock(mutex_);
        if (!active_) return;
        Close(now); active_ = false;
        if (!worked) return;
        auto known = Load(history_);
        for (size_t i = 0; i < steps_.size(); ++i) known[steps_[i].text] = took_[i];
        std::error_code ec;
        std::filesystem::create_directories(history_.parent_path(), ec);
        std::ofstream out(history_, std::ios::trunc);
        for (const auto& [text, seconds] : known) out << seconds << '\t' << text << '\n';
    }
    View Now(Clock::time_point now = Clock::now()) {
        std::scoped_lock lock(mutex_);
        if (!active_) return {};
        double total = 0.0, done = 0.0;
        for (size_t i = 0; i < steps_.size(); ++i) {
            const double weight = std::max(steps_[i].seconds, 0.2);
            total += weight;
            if (i < current_) done += weight;
            else if (i == current_) done += weight * Inside(now, weight);
        }
        shown_ = std::max(shown_, std::min(static_cast<float>(done / total), 0.99f));  // never backward
        return {true, steps_[current_].text, shown_};
    }

private:
    double Inside(Clock::time_point now, double usual) const {
        if (part_ >= 0.0f) return part_;
        const double spent = std::chrono::duration<double>(now - started_).count() / usual;
        return spent < 0.8 ? spent : 1.0 - 0.2 * std::exp(-(spent - 0.8) / 0.8);
    }
    void Close(Clock::time_point now) {
        took_[current_] = std::chrono::duration<double>(now - started_).count();
        started_ = now; part_ = -1.0f;
    }
    static std::map<std::string, double> Load(const std::filesystem::path& file) {
        std::map<std::string, double> known;
        std::ifstream in(file);
        for (std::string line; std::getline(in, line);) {
            const auto tab = line.find('\t');
            if (tab == std::string::npos) continue;
            const double seconds = std::strtod(line.c_str(), nullptr);
            if (std::isfinite(seconds) && seconds >= 0.0 && seconds < 3600.0) known[line.substr(tab + 1)] = seconds;
        }
        return known;
    }
    std::mutex mutex_;
    std::vector<Step> steps_;
    std::vector<double> took_;
    std::filesystem::path history_;
    size_t current_ = 0;
    float part_ = -1.0f, shown_ = 0.0f;
    bool active_ = false;
    Clock::time_point started_{};
};
inline LaunchProgress launchProgress;

namespace launch_step {
inline constexpr const char* Files = "Checking your game files";
inline constexpr const char* Lobby = "Preparing the lobby and underglow";
inline constexpr const char* Cars = "Preparing car colors and wheels";
inline constexpr const char* Effects = "Preparing headlights and effects";
inline constexpr const char* Maps = "Preparing custom cars and maps";
inline constexpr const char* Items = "Equipping your items";
inline constexpr const char* Menu = "Preparing the menu and profile picture";
inline constexpr const char* Style = "Preparing UE3 Style";
inline constexpr const char* Epic = "Switching the anti-cheat in Epic";
inline constexpr const char* Start = "Starting Rocket League";
}
}
