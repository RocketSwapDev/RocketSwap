#pragma once

#include <cctype>

#include <nlohmann/json.hpp>

#include "backend/GraphicsSettings.h"

// Unreal Engine 3 and UE6 Style each keep their own graphics settings. The
// game's file holds the ones of the engine in use; the other engine's wait in
// RocketSwap's own file until the player switches back.
namespace rs::graphics {

enum class EngineSwitch {
    None,      // the right settings are already in place
    Kept,      // the old engine's settings were saved, the new one has none yet
    Switched,  // the new engine's settings are back in the game's file
    Waiting,   // Rocket League is open; try again once it closed
};

struct EngineStore {
    bool ue6 = false;         // engine whose settings the game's file holds
    bool unfinished = false;  // stopped while writing the game's file
    std::array<Values, 2> saved{};
};

inline bool Empty(const Values& values) {
    return std::all_of(values.begin(), values.end(), [](const auto& v) { return v.empty(); });
}

inline EngineStore LoadEngines(const fs::path& file) {
    EngineStore store;
    try {
        nlohmann::json data;
        std::ifstream(file) >> data;
        EngineStore read;
        read.ue6 = data.at("ue6").get<bool>();
        read.unfinished = data.at("unfinished").get<bool>();
        for (size_t engine = 0; engine < 2; ++engine) {
            const auto& saved = data.at(engine ? "ue6Settings" : "ue3Settings");
            for (size_t i = 0; i < keys.size(); ++i) {
                const auto value = saved.value(keys[i], std::string{});
                // These go into the game's file, so only plain numbers and words.
                if (value.size() <= 16 && std::all_of(value.begin(), value.end(), [](unsigned char c) {
                        return (c < 128 && std::isalnum(c)) || c == '.' || c == '-'; }))
                    read.saved[engine][i] = value;
            }
        }
        store = read;
    } catch (const std::exception&) {}
    return store;
}

inline void SaveEngines(const fs::path& file, const EngineStore& store) {
    nlohmann::json data{{"version", 1}, {"ue6", store.ue6}, {"unfinished", store.unfinished}};
    for (size_t engine = 0; engine < 2; ++engine) {
        auto& saved = data[engine ? "ue6Settings" : "ue3Settings"] = nlohmann::json::object();
        for (size_t i = 0; i < keys.size(); ++i)
            if (!store.saved[engine][i].empty()) saved[keys[i]] = store.saved[engine][i];
    }
    fs::create_directories(file.parent_path());
    const auto temp = file.wstring() + L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << data.dump(2);
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Your graphics settings could not be saved, so they were left unchanged.");
}

// Saves the settings in use for the engine the player leaves, then brings back
// the ones of the engine they picked. Throws without touching the game's file
// when something cannot be saved first.
inline EngineSwitch SwitchEngine(const fs::path& game, const fs::path& file, bool ue6, bool running) {
    auto store = LoadEngines(file);
    if (store.ue6 == ue6 && !store.unfinished) return EngineSwitch::None;
    std::error_code ec;
    if (!fs::exists(game, ec)) return EngineSwitch::None;  // the game was never started
    if (running) return EngineSwitch::Waiting;
    Config config;
    config.Load(game);
    // After an interrupted switch the file may already hold the other settings.
    if (!store.unfinished) store.saved[store.ue6] = config.current;
    const auto& wanted = store.saved[ue6];
    const bool known = !Empty(wanted);
    if (known) {
        store.unfinished = true;
        SaveEngines(file, store);
        config.Select(wanted);
        config.Save(false, false);
    }
    store.ue6 = ue6;
    store.unfinished = false;
    SaveEngines(file, store);
    return known ? EngineSwitch::Switched : EngineSwitch::Kept;
}

}  // namespace rs::graphics
