// Checks how UE3 Ray Marched finds the game's camera, and that its file never stays in the way.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "backend/OfflineSession.h"
#include "effects.h"

namespace fs = std::filesystem;
using rs::offline::Session; using rs::offline::State; using rs::offline::kLive; using rs::offline::kParked;

static void Check(bool ok, const char* what) { if (!ok) { std::printf("FAILED: %s\n", what); std::exit(1); } }
static void Put(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

static void Camera() {
    const float aspect = 16.0f / 9.0f, tanX = 1.2f, tanY = tanX / aspect, scale = 0.99998f, offset = -9.9998f;
    const float a = 0.7f, b = -0.3f, eye[3] = {1200.0f, -3400.0f, 250.0f};
    const float f[3] = {std::cos(b) * std::cos(a), std::cos(b) * std::sin(a), std::sin(b)}, r[3] = {-std::sin(a), std::cos(a), 0.0f};
    const float u[3] = {-std::sin(b) * std::cos(a), -std::sin(b) * std::sin(a), std::cos(b)};
    for (const bool flipped : {false, true}) for (const bool absolute : {false, true}) {
        float data[64]{};
        for (int i = 0; i < 8; ++i) data[i] = 0.5f;
        float row[4][4]{};
        for (int k = 0; k < 3; ++k) { row[0][k] = r[k] / tanX; row[1][k] = u[k] / tanY; row[2][k] = f[k] * scale; row[3][k] = f[k]; }
        row[2][3] = offset;
        if (absolute) for (auto& line : row) line[3] -= line[0] * eye[0] + line[1] * eye[1] + line[2] * eye[2];
        for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) data[8 + (flipped ? i * 4 + k : k * 4 + i)] = row[i][k];
        if (!absolute) for (int k = 0; k < 3; ++k) data[28 + k] = -eye[k];
        offline::CameraSource found;
        Check(offline::FindCamera(data, 64, aspect, found) && found.known, "the camera is found");
        Check(found.at == 32 && found.flipped == flipped, "at the right place");
        Check(std::abs(found.tanX - tanX) < 1e-3f && std::abs(found.tanY - tanY) < 1e-3f, "with its field of view");
        Check(std::abs(found.scale - scale) < 1e-3f && std::abs(found.offset - offset) < 0.02f, "and its depth");
        Check(found.position == (absolute ? 0u : 1u), "and its position");
        offline::CameraSource wrong;
        Check(!offline::FindCamera(data, 64, 1.0f, wrong), "a square shadow camera does not count");
    }
    std::mt19937 random(7); std::uniform_real_distribution<float> any(-2.0f, 2.0f);
    for (int i = 0; i < 20000; ++i) {
        float data[64]; for (float& v : data) v = any(random);
        offline::CameraSource wrong;
        Check(!offline::FindCamera(data, 64, aspect, wrong), "other numbers are not a camera");
    }
    float identity[16]{}; for (int i = 0; i < 4; ++i) identity[i * 5] = 1.0f;
    offline::CameraSource wrong;
    Check(!offline::FindCamera(identity, 16, 1.0f, wrong), "an empty matrix is not a camera");
}

static void Sessions() {
    const fs::path folder = fs::temp_directory_path() / (L"rs-offline-test-" + std::to_wstring(GetCurrentProcessId()));
    fs::create_directories(folder);
    const auto live = folder / kLive, parked = folder / kParked;
    const std::string ours = std::string("MZ...") + rs::offline::kMark;
    const auto clean = [&] { return !fs::exists(live) && !fs::exists(parked); };

    Put(parked, ours);
    { Session s(folder, 0);
      Check(s.Step({}, 10) == State::Waiting && !fs::exists(live), "nothing is added before the game starts");
      Check(s.Step({true, false}, 20) == State::Starting && fs::exists(live), "added when the game starts without the anti-cheat");
      fs::rename(live, parked);  // what the layer does itself
      Check(s.Step({true, false}, 30) == State::Running, "running once the game loaded it");
      Check(s.Step({}, 40) == State::Off && clean(), "gone after the game"); }
    Put(parked, ours);
    { Session s(folder, 0); s.Step({true, false}, 10); fs::rename(live, parked); s.Step({true, false, true}, 20);
      Check(s.Step({false, false, true}, 30) == State::Stopped && s.Over() && clean(), "closed before its first pictures"); }
    Put(parked, ours);
    { Session s(folder, 0);
      Check(s.Step({false, true}, 10) == State::AntiCheat && clean(), "the anti-cheat starts first: nothing is added"); }
    Put(parked, ours);
    { Session s(folder, 0);
      Check(s.Step({true, true}, 10) == State::AntiCheat && clean(), "the game and the anti-cheat together: nothing is added"); }
    Put(parked, ours);
    { Session s(folder, 0); s.Step({true, false}, 10);
      Check(s.Step({true, true}, 20) == State::AntiCheat && clean(), "the anti-cheat shows up late: taken out again"); }
    Put(parked, ours);
    { Session s(folder, 0); s.Step({true, false}, 10);
      Check(s.Step({true, false}, 59000) == State::Starting, "a slow start gets time");
      Check(s.Step({true, false}, 60010) == State::NotLoaded && clean(), "not used: taken out again"); }
    Put(parked, ours);
    { Session s(folder, 0); s.Step({true, false}, 10);
      Check(s.Step({}, 20) == State::NotLoaded && clean(), "the game closed right away"); }
    Put(parked, ours);
    { Session s(folder, 1000, 500);
      Check(s.Step({}, 1400) == State::Waiting && s.Step({}, 1500) == State::Late && s.Over() && clean(), "never started"); }
    // Someone else's d3d11.dll is never touched.
    Put(parked, ours); Put(live, "MZ another mod");
    { Session s(folder, 0);
      Check(s.Step({true, false}, 10) == State::Failed && fs::exists(live) && !fs::exists(parked), "another mod stays");
      Check(rs::offline::Remove(folder) && fs::exists(live), "and survives the clean-up"); }
    Put(live, ours);
    Check(rs::offline::Remove(folder) && clean(), "a leftover of ours is removed");
    fs::remove_all(folder);
}

static void Keys() {
    using rs::offline::WithKey;
    Check(WithKey("enabled=1\nquality=4\nupscale=0\nkey=121\n", 67) == "enabled=1\nquality=4\nupscale=0\nkey=67\n", "the compare key changes");
    Check(WithKey("enabled=1\nquality=4", 67) == "enabled=1\nquality=4\nkey=67\n", "settings without a key get one");
    Check(WithKey("key=121\r\nglow=0.5\r\n", 120) == "glow=0.5\r\nkey=120\n", "other values stay");
    Check(WithKey("", 120) == "key=120\n", "empty settings too");
}

int main() {
    Camera();
    Keys();
    Sessions();
    std::puts("UE3 Ray Marched contracts passed");
    return 0;
}
