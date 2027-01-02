#include "ui/components/GraphicsPanel.h"

#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <vector>

#include "backend/EngineStyle.h"
#include "ui/components/Button.h"
#include "ui/components/Dropdown.h"
#include "ui/components/Panel.h"
#include "ui/components/Toast.h"
#include "ui/components/Toggle.h"
#include "ui/core/Layout.h"
#include "ui/theme/Theme.h"

namespace rs::ui {
namespace {

struct Graphics {
    graphics::Config config;
    int preset = 0;
    bool attempted = false;
    bool hasBackup = false;
    std::string error;
    std::filesystem::file_time_type modified{};
    unsigned long long checkAt = 0;
};
Graphics& Shared() { static Graphics value; return value; }

void Reload(Graphics& g) {
    g.attempted = true;
    try {
        const auto path = backend::GraphicsSettingsFile();
        std::error_code ec;
        g.modified = std::filesystem::last_write_time(path, ec);
        g.config.Load(path);
        g.hasBackup = std::filesystem::is_regular_file(g.config.Backup());
        g.preset = 0;
        g.error.clear();
    } catch (const std::exception& e) { g.error = e.what(); }
}

// Rocket League rewrites the file when its own options change. Follow it, but
// never throw away edits that were not applied yet.
void Refresh(Graphics& g) {
    if (!g.attempted) { Reload(g); return; }
    const auto now = GetTickCount64();
    if (now < g.checkAt) return;
    g.checkAt = now + 1000;
    if (g.error.empty() && g.config.current != g.config.pending) return;
    try {
        std::error_code ec;
        const auto modified = std::filesystem::last_write_time(backend::GraphicsSettingsFile(), ec);
        if (!ec && modified != g.modified) Reload(g);
    } catch (...) {}
}

void Save(Graphics& g, bool restore, bool running) {
    g.config.Save(restore, running);
    std::error_code ec;
    g.modified = std::filesystem::last_write_time(g.config.path, ec);
    g.hasBackup = true;
    if (restore) g.preset = 0;
}

ImRect BeginGroup(ImRect& area, float contentHeight) {
    const theme::Metrics& m = theme::M();
    const ImRect panel = TakeTop(area, contentHeight + m.md * 2.0f);
    Surface(panel);
    return Inset(panel, 0.0f, m.md);
}

}  // namespace

GraphicsLevel CurrentGraphicsLevel() {
    Graphics& g = Shared();
    Refresh(g);
    if (!g.error.empty()) return GraphicsLevel::Unknown;
    return graphics::Maxed(g.config.current) ? GraphicsLevel::Max : GraphicsLevel::Lower;
}

graphics::EngineSwitch SwitchEngineGraphics(bool gameRunning) {
    const auto result = backend::SyncEngineGraphics(gameRunning);
    if (result == graphics::EngineSwitch::Switched) Reload(Shared());
    return result;
}

bool MaxOutGraphics(bool gameRunning, std::string& error) {
    Graphics& g = Shared();
    Reload(g);
    if (!g.error.empty()) { error = g.error; return false; }
    try {
        // Never max out the other engine's settings by mistake.
        if (SwitchEngineGraphics(gameRunning) == graphics::EngineSwitch::Waiting)
            throw std::runtime_error("Close Rocket League first.");
        auto best = graphics::Preset(graphics::kMaxPreset);
        best[1].clear();  // keep the player's own motion blur and VSync choice
        best[8].clear();
        g.config.Select(best);
        Save(g, false, gameRunning);
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        Reload(g);
        return false;
    }
}

void DrawGraphicsPanel(ImRect& area, PageContext& context, const char* advice, bool busy) {
    Graphics& g = Shared();
    Refresh(g);
    const auto& m = theme::M();
    const auto width = area.GetWidth();
    const float control = (std::min)(210.f * theme::Active().scale(), width * .42f);
    auto heading = [&](const char* title, const char* text) {
        SectionHeading(TakeTop(area, SectionHeadingHeight(title, text, width) + m.md), title, text);
    };
    auto row = [&](ImRect& group, const char* label, float size, float h) {
        auto bounds = TakeTop(group, m.rowHeight);
        if (group.GetHeight() > m.rowHeight * .5f) RowDivider(ImRect(bounds.Min.x, bounds.Max.y, bounds.Max.x, bounds.Max.y + 1), m.xl);
        return ListRow(bounds, label, nullptr, size, false, h);
    };
    auto button = [&](ImRect& group, const char* title, const char* label, bool disabled, bool primary = false) {
        ButtonOptions options;
        options.size = ButtonSize::Small;
        options.disabled = disabled;
        options.variant = primary ? ButtonVariant::Primary : ButtonVariant::Secondary;
        return Button(title, row(group, title, ButtonWidth(label, options), ButtonHeight(options.size)), label, options);
    };
    if (!g.error.empty()) {
        heading("Graphics unavailable", g.error.c_str());
        auto retry = BeginGroup(area, m.rowHeight);
        if (button(retry, "Read settings again", "Reload", false)) Reload(g);
        return;
    }
    auto& config = g.config;
    auto& preset = g.preset;
    context.services.game->Refresh();
    const bool running = context.services.game->Status().running;
    const bool blocked = running || busy;
    heading("Rocket League graphics", running ? "Close Rocket League to apply or restore settings." : advice);
    static const std::vector<std::string> names{"Custom", "Potato", "Competitive", "Balanced", "Ultra"};
    auto actions = BeginGroup(area, m.rowHeight * 4);
    if (Dropdown("##graphicsPreset", row(actions, "Preset", control, DropdownHeight()), names, preset) && preset)
        config.Select(graphics::Preset(preset));
    auto save = [&](bool restore) {
        try {
            Save(g, restore, running);
            PushToast(ToastTone::Success, restore ? "Original graphics restored" : "Graphics applied", "Launch Rocket League to check the result.");
        } catch (const std::exception& e) { PushToast(ToastTone::Error, "Could not apply graphics", e.what()); }
    };
    if (button(actions, "Back up and apply changes", "Apply", blocked || config.current == config.pending, true)) save(false);
    if (button(actions, "Original graphics settings", "Restore", blocked || !g.hasBackup)) save(true);
    if (button(actions, "Discard edits and read game settings", "Reload", false)) Reload(g);
    SkipTop(area, m.x3l);
    heading("Fine tuning", "Adjust individual settings before applying. Reload if you changed options in the game.");
    static constexpr std::array labels{"Dynamic shadows", "Motion blur", "Depth of field", "Ambient occlusion", "Bloom", "Light shafts", "Lens flares", "Distortion", "VSync"};
    static constexpr std::pair<size_t, const char*> switches[]{{0, labels[0]}, {1, labels[1]}, {2, labels[2]}, {3, labels[3]}, {4, labels[4]},
        {5, labels[5]}, {6, labels[6]}, {7, labels[7]}, {8, labels[8]}, {13, "High quality shaders"}};
    static const std::array<std::vector<std::string>, 4> choices{{
        {"50%", "60%", "70%", "75%", "80%", "85%", "90%", "95%", "100%"},
        {"Low", "Medium", "High"}, {"High", "Low"}, {"1x", "2x", "4x", "8x", "16x"}
    }};
    static const std::array<std::vector<int>, 4> numbers{{
        {50,60,70,75,80,85,90,95,100}, {0,1,2}, {0,1}, {1,2,4,8,16}
    }};
    static constexpr std::array titles{"Render scale", "Detail mode", "Particle detail", "Anisotropic filtering"};
    const auto count = std::count_if(config.pending.begin(), config.pending.end(), [](const auto& v){ return !v.empty(); });
    auto options = BeginGroup(area, m.rowHeight * static_cast<float>(count));
    for (size_t i = 0; i < choices.size(); ++i) {
        auto& value = config.pending[labels.size() + i];
        if (value.empty()) continue;
        const auto& list = numbers[i];
        const auto it = std::find(list.begin(), list.end(), std::atoi(value.c_str()));
        int selected = it == list.end() ? -1 : static_cast<int>(it - list.begin());
        DropdownOptions opt;
        opt.placeholder = value.c_str();
        if (Dropdown(titles[i], row(options, titles[i], control, DropdownHeight()), choices[i], selected, opt)) {
            value = std::to_string(list[selected]) + (i ? "" : ".000000");
            preset = 0;
        }
    }
    for (const auto& [i, label] : switches) {
        auto& value = config.pending[i];
        if (value.empty()) continue;
        bool on = graphics::On(value);
        if (Toggle(graphics::keys[i], row(options, label, ToggleSize().x, ToggleSize().y), on)) {
            value = on ? "True" : "False";
            preset = 0;
        }
    }
    SkipTop(area, m.xl);
}

}  // namespace rs::ui
