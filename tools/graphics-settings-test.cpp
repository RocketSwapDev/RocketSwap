#include "backend/EngineGraphics.h"
#include "app/FpsComparison.h"
#include <iostream>

namespace fs = std::filesystem;
void Check(bool ok) {
    if (!ok) throw std::runtime_error("Graphics contract failed");
}

int wmain(int argc, wchar_t** argv) {
    try {
        using namespace rs::graphics;
        const auto folder = fs::temp_directory_path() / (L"rs-graphics-" + std::to_wstring(GetCurrentProcessId()));
        Check(fs::create_directory(folder));
        const auto path = folder / L"settings.ini";
        const std::string fixture = "\xEF\xBB\xBF[SystemSettings]\r\nDynamicLights=True\r\n"
            "  ScreenPercentage = 100.000000 ; scale\r\nDistortion=True\r\n"
            "[SystemSettingsEditor]\r\nScreenPercentage=90.000000\r\nDistortion=True";
        std::ofstream(path, std::ios::binary) << fixture;
        Config config;
        config.Load(path);
        config.Select(Preset(2));
        bool blocked = false;
        try { config.Save(false, true); } catch (...) { blocked = true; }
        Check(blocked && !fs::exists(config.Backup()) && Read(path) == fixture);
        config.Save(false, false);
        Check(Read(config.Backup()) == fixture);
        Check(Read(path).find("  ScreenPercentage = 85.000000 ; scale\r\nDistortion=False") != std::string::npos);
        Check(Read(path).ends_with("[SystemSettingsEditor]\r\nScreenPercentage=90.000000\r\nDistortion=True"));
        Check(Read(path).find("DynamicLights=True") != std::string::npos);
        for (int i = 1; i <= 4; ++i) {
            config.Select(Preset(i));
            config.Save(false, false);
            Check(Read(config.Backup()) == fixture);
        }
        std::ofstream(path, std::ios::binary | std::ios::app) << "\r\nKeep=1";
        blocked = false;
        try { config.Save(true, false); } catch (...) { blocked = true; }
        Check(blocked);
        config.Load(path);
        config.Save(true, false);
        Check(Read(path) == fixture + "\r\nKeep=1");
        // Max = Ultra; motion blur and VSync are the player's own choice.
        Values low{}; low.fill("False"); low[9] = "100.000000"; low[10] = "0"; low[11] = "1"; low[12] = "4";
        Check(!Maxed(low) && !Maxed(Preset(3)) && Maxed(Preset(kMaxPreset)));
        auto own = Preset(kMaxPreset); own[1] = "True"; own[8] = "True"; own[12] = "1";
        Check(!Maxed(own)); own[12] = "16"; Check(Maxed(own));
        own[10] = "1"; Check(!Maxed(own)); own[10].clear(); own[13].clear(); Check(Maxed(own));
        // Each engine keeps its own settings, and only while the game is closed.
        {
            const auto store = folder / L"engines/graphics.json";
            const auto level = [&] { Config c; c.Load(path); return c.current; };
            const std::string ini = "[SystemSettings]\r\nMotionBlur=True\r\nBloom=False\r\nScreenPercentage=85.000000\r\nDetailMode=0\r\nResX=1920\r\n";
            std::ofstream(path, std::ios::binary | std::ios::trunc) << ini;
            fs::remove(config.Backup());
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::None && !fs::exists(store));
            Check(SwitchEngine(path, store, true, true) == EngineSwitch::Waiting && !fs::exists(store));
            Check(SwitchEngine(path, store, true, false) == EngineSwitch::Kept && Read(path) == ini);
            Config ue6; ue6.Load(path); ue6.Select(Preset(kMaxPreset)); ue6.Save(false, false);
            const auto best = level();
            Check(Read(path) != ini && Maxed(best));
            Check(SwitchEngine(path, store, true, false) == EngineSwitch::None && level() == best);
            Check(SwitchEngine(path, store, false, true) == EngineSwitch::Waiting && level() == best);
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::Switched && Read(path) == ini);
            // Options changed in the game stay with the engine that was in use.
            auto changed = Read(path); changed.replace(changed.find("85.000000"), 9, "90.000000");
            std::ofstream(path, std::ios::binary | std::ios::trunc) << changed;
            Check(SwitchEngine(path, store, true, false) == EngineSwitch::Switched && level() == best);
            // Stopped while writing: the saved settings win, whatever the file holds.
            auto stopped = LoadEngines(store); stopped.unfinished = true; SaveEngines(store, stopped);
            std::ofstream(path, std::ios::binary | std::ios::trunc) << changed;
            Check(SwitchEngine(path, store, true, false) == EngineSwitch::Switched && level() == best);
            stopped = LoadEngines(store); stopped.ue6 = false; stopped.unfinished = true; SaveEngines(store, stopped);
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::Switched && Read(path) == changed);
            Check(!LoadEngines(store).unfinished && Read(config.Backup()) == ini);
            // A file that cannot be written keeps the switch open and the settings safe.
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY);
            blocked = false;
            try { SwitchEngine(path, store, true, false); } catch (...) { blocked = true; }
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
            Check(blocked && Read(path) == changed);
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::Switched && Read(path) == changed);
            // A damaged or edited store never puts odd text in the game's file.
            std::ofstream(store, std::ios::trunc) << R"({"ue6":true,"unfinished":false,"ue3Settings":{"Bloom":"True\nX=1","DetailMode":"1"},"ue6Settings":{}})";
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::Switched);
            Check(Read(path).find("\nX=1") == std::string::npos && Read(path).find("Bloom=False") != std::string::npos &&
                  Read(path).find("DetailMode=1") != std::string::npos);
            std::ofstream(store, std::ios::trunc) << "{broken";
            Check(SwitchEngine(path, store, false, false) == EngineSwitch::None);
            fs::remove_all(folder / L"engines");
        }
        // Upscaling lowers the render scale for one start of the game and puts the player's own back.
        {
            const auto note = folder / L"scale/render-scale.json";
            const auto scale = [&] { Config c; c.Load(path); return c.current[kRenderScale]; };
            const std::string ini = "[SystemSettings]\r\nBloom=False\r\nScreenPercentage=85.000000\r\nResX=1920\r\n";
            const auto put = [&](const std::string& text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; };
            put(ini);
            RestoreScale(path, note);
            Check(Read(path) == ini);
            LowerScale(path, note, 67);
            Check(scale() == "67.000000" && fs::exists(note));
            LowerScale(path, note, 50);                       // a second start without a clean-up in between
            Check(scale() == "50.000000");
            LowerScale(path, note, 77);
            Check(scale() == "77.000000");
            RestoreScale(path, note);
            Check(Read(path) == ini && !fs::exists(note));
            LowerScale(path, note, 100);                      // Native draws everything, also when the player's own is lower
            Check(scale() == "100.000000");
            RestoreScale(path, note);
            Check(Read(path) == ini && !fs::exists(note));
            LowerScale(path, note, 58);                       // the player picks another one in the game
            auto own = Read(path); own.replace(own.find("58.000000"), 9, "90.000000"); put(own);
            RestoreScale(path, note);
            Check(Read(path) == own && !fs::exists(note));
            for (const char* bad : {"{broken", "[]", R"({"before":5,"used":"90.000000"})", R"({"before":"x\ny","used":"90.000000"})", R"({"before":"9999","used":"90.000000"})"}) {
                std::ofstream(note, std::ios::trunc) << bad;
                RestoreScale(path, note);
                Check(Read(path) == own && !fs::exists(note));
            }
            fs::remove_all(folder / L"scale");
        }
        fs::remove(config.Backup());
        if (argc == 2) {
            const auto original = Read(argv[1]);
            std::ofstream(path, std::ios::binary) << original;
            config.Load(path);
            config.Select(Preset(2));
            for (size_t i = 0; i < keys.size(); ++i)
                if (config.pending[i] != config.current[i]) std::cout << keys[i] << " -> " << config.pending[i] << '\n';
            config.Save(false, false);
            config.Save(true, false);
            Check(Read(path) == original);
            fs::remove(config.Backup());
        }
        fs::remove(path);
        fs::remove(folder);
        rs::app::FpsComparison sample;
        sample.Start(1);
        for (int i = 0; i < 3500; ++i) sample.Add(10);
        Check(!sample.slot && sample.before == 100);
        sample.Start(2);
        for (int i = 0; i < 7000; ++i) sample.Add(5);
        Check(!sample.slot && sample.after == 200 && sample.before == 100);
        std::cout << "PASS: presets, backup, restore, settings per engine, running game guard, stale file guard and FPS comparison\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
