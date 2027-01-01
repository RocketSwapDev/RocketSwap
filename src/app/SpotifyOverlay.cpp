#include "app/SpotifyOverlay.h"

#include <objbase.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

#include "app/Localization.h"
#include "app/PreferencesFile.h"
#include "app/SpotifyCard.h"
#include "backend/NowPlaying.h"
#include "ui/ConsoleLog.h"

namespace rs::app {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr wchar_t kClassName[] = L"RocketSwapSpotifyOverlay";
constexpr double kShowAfterChange = 8.0;  // seconds, for "only when the song changes"

std::filesystem::path SettingsPath() {
    wchar_t local[MAX_PATH]{};
    return GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)
        ? std::filesystem::path(local) / L"RocketSwapRS" / L"SpotifyOverlay" / L"settings.json"
        : std::filesystem::path();
}

bool IsGameProcess(DWORD pid) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool game = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
        if (entry.th32ProcessID != pid) continue;
        game = _wcsicmp(entry.szExeFile, L"RocketLeague.exe") == 0;
        break;
    }
    CloseHandle(snapshot);
    return game;
}

// The window the player is looking at, when that is Rocket League.
class GameWatch {
public:
    HWND Foreground() {
        const HWND window = GetForegroundWindow();
        DWORD pid = 0;
        if (!window || IsIconic(window) || !GetWindowThreadProcessId(window, &pid)) return nullptr;
        if (pid != pid_) { pid_ = pid; game_ = IsGameProcess(pid); }
        return game_ ? window : nullptr;
    }

private:
    DWORD pid_ = 0;
    bool game_ = false;
};

HWND FindGameWindow() {
    HWND found = nullptr;
    EnumWindows([](HWND window, LPARAM result) -> BOOL {
        RECT box{};
        DWORD pid = 0;
        if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetWindowRect(window, &box) ||
            (!IsIconic(window) && box.bottom - box.top < 200)) return TRUE;
        wchar_t type[64]{};
        GetClassNameW(window, type, 64);
        if (wcscmp(type, kClassName) == 0 || !GetWindowThreadProcessId(window, &pid) || !IsGameProcess(pid)) return TRUE;
        *reinterpret_cast<HWND*>(result) = window;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}

// A layered window that never takes focus. Clicks go through it until it is made
// interactive; then it can be dragged, resized at its corners, or has a button.
class CardWindow {
public:
    enum class Grab { None, Move, TopLeft, TopRight, BottomLeft, BottomRight };

    bool Create() {
        WNDCLASSW type{};
        type.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
            auto* self = reinterpret_cast<CardWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
            switch (message) {
                case WM_NCHITTEST: return self && self->interactive_ ? HTCLIENT : HTTRANSPARENT;
                case WM_MOUSEACTIVATE: return MA_NOACTIVATE;  // the game keeps the focus
                case WM_SETCURSOR: if (self) { self->ShowCursorFor(self->grab_ == Grab::None ? self->Under() : self->grab_); return TRUE; } break;
                case WM_LBUTTONDOWN: if (self) self->Press(); return 0;
                case WM_LBUTTONUP: ReleaseCapture(); return 0;
                case WM_CAPTURECHANGED: if (self) self->grab_ = Grab::None; return 0;
            }
            return DefWindowProcW(window, message, wParam, lParam);
        };
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = kClassName;
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                  kClassName, L"RocketSwap Spotify Overlay", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                                  type.hInstance, nullptr);
        if (window_) SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        dc_ = CreateCompatibleDC(nullptr);
        return window_ && dc_;
    }
    ~CardWindow() {
        if (dc_) DeleteDC(dc_);
        if (bitmap_) DeleteObject(bitmap_);
        if (window_) DestroyWindow(window_);
    }
    void Hide() {
        SetInteractive(false);
        if (shown_) ShowWindow(window_, SW_HIDE);
        shown_ = false;
    }
    void SetInteractive(bool interactive) {
        if (interactive == interactive_) return;
        interactive_ = interactive;
        clicked_ = false;
        if (!interactive && grab_ != Grab::None) ReleaseCapture();
        const LONG_PTR style = GetWindowLongPtrW(window_, GWL_EXSTYLE);
        SetWindowLongPtrW(window_, GWL_EXSTYLE, interactive ? style & ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT) : style | WS_EX_TRANSPARENT);
    }
    Grab Held() const { return grab_; }
    const RECT& HeldCard() const { return start_; }  // the card when it was grabbed
    POINT Moved() const {
        POINT at{};
        GetCursorPos(&at);
        return {at.x - from_.x, at.y - from_.y};
    }
    bool TakeClick() { return std::exchange(clicked_, false); }
    void Show(const CardImage& image, POINT at, float opacity) {
        if (image.width != width_ || image.height != height_) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(info.bmiHeader);
            info.bmiHeader.biWidth = image.width;
            info.bmiHeader.biHeight = -image.height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            void* bits = nullptr;
            const HBITMAP next = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!next) return;
            SelectObject(dc_, next);
            if (bitmap_) DeleteObject(bitmap_);
            bitmap_ = next; bits_ = bits; width_ = image.width; height_ = image.height;
        }
        std::memcpy(bits_, image.bgra.data(), image.bgra.size());
        pad_ = image.pad;
        button_ = {image.button[0], image.button[1], image.button[2], image.button[3]};
        SIZE size{width_, height_};
        POINT source{0, 0};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255.0f)), AC_SRC_ALPHA};
        UpdateLayeredWindow(window_, nullptr, &at, &size, dc_, &source, 0, &blend, ULW_ALPHA);
        if (!shown_)
            SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        shown_ = true;
    }

private:
    POINT Local() const {
        POINT at{};
        RECT box{};
        GetCursorPos(&at);
        GetWindowRect(window_, &box);
        return {at.x - box.left, at.y - box.top};
    }
    Grab Under() const {
        if (!IsRectEmpty(&button_)) return Grab::None;
        const POINT at = Local();
        const int reach = pad_ * 2;
        const bool left = at.x < reach, right = at.x >= width_ - reach, top = at.y < reach, bottom = at.y >= height_ - reach;
        if (top && left) return Grab::TopLeft;
        if (top && right) return Grab::TopRight;
        if (bottom && left) return Grab::BottomLeft;
        if (bottom && right) return Grab::BottomRight;
        return Grab::Move;
    }
    void ShowCursorFor(Grab grab) const {
        LPCWSTR shape = grab == Grab::Move ? IDC_SIZEALL
                      : grab == Grab::TopLeft || grab == Grab::BottomRight ? IDC_SIZENWSE
                      : grab == Grab::TopRight || grab == Grab::BottomLeft ? IDC_SIZENESW
                      : PtInRect(&button_, Local()) ? IDC_HAND : IDC_ARROW;
        SetCursor(LoadCursorW(nullptr, shape));
    }
    void Press() {
        if (!interactive_) return;
        if (!IsRectEmpty(&button_)) { clicked_ = PtInRect(&button_, Local()) != FALSE; return; }
        grab_ = Under();
        GetCursorPos(&from_);
        GetWindowRect(window_, &start_);
        InflateRect(&start_, -pad_, -pad_);
        SetCapture(window_);
    }

    HWND window_ = nullptr;
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    void* bits_ = nullptr;
    int width_ = 0, height_ = 0, pad_ = 0;
    bool shown_ = false, interactive_ = false, clicked_ = false;
    Grab grab_ = Grab::None;
    POINT from_{};
    RECT start_{}, button_{};
};

std::wstring Wide(const char* utf8) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(std::max(1, length)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide.data(), length);
    wide.pop_back();
    return wide;
}

}  // namespace

SpotifyOverlay& SpotifyOverlay::Instance() {
    backend::NowPlayingReader::Instance();  // outlives the overlay thread
    static SpotifyOverlay instance;
    return instance;
}

void SpotifyOverlay::Initialize(const std::filesystem::path& assets) {
    fonts_ = assets / L"fonts";
    if (const auto text = ReadPreferencesText(SettingsPath())) Apply(ReadSpotifyOverlay(*text));
    unsaved_ = false;
}

SpotifyOverlaySettings SpotifyOverlay::Settings() const {
    std::lock_guard lock(mutex_);
    return settings_;
}

void SpotifyOverlay::Apply(const SpotifyOverlaySettings& settings) {
    {
        std::lock_guard lock(mutex_);
        if (settings == settings_) return;
        settings_ = settings;
        unsaved_ = true;
        changedAt_ = Clock::now();
    }
    wake_.notify_all();
    if (settings.enabled) StartThread();
}

void SpotifyOverlay::StartThread() {
    if (!thread_.joinable()) thread_ = std::thread([this] { Run(); });
}

bool SpotifyOverlay::StartEditing() {
    const HWND game = FindGameWindow();
    if (!game) return false;
    {
        std::lock_guard lock(mutex_);
        editing_ = true;
    }
    wake_.notify_all();
    StartThread();
    if (IsIconic(game)) ShowWindow(game, SW_RESTORE);
    SetForegroundWindow(game);
    return true;
}

void SpotifyOverlay::StopEditing() {
    std::lock_guard lock(mutex_);
    editing_ = false;
}

bool SpotifyOverlay::Editing() const {
    std::lock_guard lock(mutex_);
    return editing_;
}

void SpotifyOverlay::Tick() {
    bool save = false;
    {
        std::lock_guard lock(mutex_);
        save = unsaved_ && Clock::now() - changedAt_ > 400ms;
    }
    if (save) Save();
}

void SpotifyOverlay::Save() {
    SpotifyOverlaySettings settings;
    {
        std::lock_guard lock(mutex_);
        unsaved_ = false;
        settings = settings_;
    }
    const auto path = SettingsPath();
    if (path.empty() || !WritePreferencesText(path, WriteSpotifyOverlay(settings), 3))
        ui::LogError("Spotify Overlay", "Your overlay settings could not be saved.");
}

void SpotifyOverlay::StopThread() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void SpotifyOverlay::Shutdown() {
    StopThread();
    if (unsaved_) Save();
}

void SpotifyOverlay::Run() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    {
        using Grab = CardWindow::Grab;
        SpotifyCard card(fonts_), hintCard(fonts_);
        CardWindow window, hintWindow;
        CardImage hint;
        GameWatch game;
        CardImage image;
        backend::NowPlaying song;  // keeps the last song while the card fades out
        const bool ready = window.Create() && hintWindow.Create();
        const auto started = Clock::now();
        auto previous = started;
        float visible = 0.0f, sizeBefore = 1.0f;
        bool hidden = false, keyWasDown = false, changed = false;
        auto pause = 200ms;
        while (ready) {
            SpotifyOverlaySettings settings;
            bool editing = false;
            {
                std::unique_lock lock(mutex_);
                wake_.wait_for(lock, pause, [this] { return stopping_; });
                if (!settings_.enabled && !editing_) {
                    window.Hide();
                    hintWindow.Hide();
                    visible = 0.0f;
                    hidden = false;
                    wake_.wait(lock, [this] { return stopping_ || settings_.enabled || editing_; });
                }
                if (stopping_) break;
                settings = settings_;
                editing = editing_;
            }
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);

            const auto now = Clock::now();
            const float step = std::min(0.1f, std::chrono::duration<float>(now - previous).count());
            previous = now;
            const HWND gameWindow = game.Foreground();
            RECT client{};
            if (!gameWindow || !GetClientRect(gameWindow, &client) || client.bottom < 200) {
                window.Hide();
                hintWindow.Hide();
                visible = 0.0f;
                pause = 200ms;
                // Nothing left to edit once the game has closed.
                if (editing && !FindGameWindow()) StopEditing();
                continue;
            }
            if (editing && (hintWindow.TakeClick() || (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0)) {
                StopEditing();
                editing = false;
            }
            const int key = SpotifyOverlayVirtualKey(settings.key);
            const bool keyDown = key && (GetAsyncKeyState(key) & 0x8000) != 0;
            if (keyDown && !keyWasDown) hidden = !hidden;
            keyWasDown = keyDown;
            if (!key) hidden = false;

            const auto current = backend::NowPlayingReader::Instance().Current(settings.anyPlayer);
            if (current.active) song = current;
            else if (editing) song = backend::SampleSong();
            const bool show = editing || (settings.enabled && current.active && !hidden && (current.playing || !settings.hideWhenPaused) &&
                (!settings.onlyOnChange || std::chrono::duration<double>(now - current.changedAt).count() < kShowAfterChange));
            visible = std::clamp(visible + (show ? step : -step) / 0.25f, 0.0f, 1.0f);
            if (visible <= 0.0f) {
                window.Hide();
                hintWindow.Hide();
                pause = show ? 16ms : 60ms;
                continue;
            }
            // The card keeps its share of the screen at every game resolution.
            const float screen = std::clamp(static_cast<float>(client.bottom) / 1080.0f, 0.6f, 3.0f);
            POINT origin{};
            ClientToScreen(gameWindow, &origin);
            window.SetInteractive(editing);
            const Grab grab = window.Held();
            const RECT& held = window.HeldCard();
            const POINT moved = grab == Grab::None ? POINT{} : window.Moved();
            const bool fromLeft = grab == Grab::TopLeft || grab == Grab::BottomLeft;
            const bool fromTop = grab == Grab::TopLeft || grab == Grab::TopRight;
            const bool resizing = grab != Grab::None && grab != Grab::Move;
            if (resizing) {
                // The opposite corner stays where it is.
                if (!changed) sizeBefore = settings.size;
                const float w = static_cast<float>(held.right - held.left), h = static_cast<float>(held.bottom - held.top);
                settings.size = ResizeOverlay(w + static_cast<float>(fromLeft ? -moved.x : moved.x),
                                              h + static_cast<float>(fromTop ? -moved.y : moved.y), w / sizeBefore, h / sizeBefore);
            }
            if (!card.Draw(song, settings, settings.size * screen, std::chrono::duration<double>(now - started).count(), image,
                           editing ? screen : 0.0f)) {
                window.Hide();
                pause = 1000ms;
                continue;
            }
            const int cardW = image.width - image.pad * 2, cardH = image.height - image.pad * 2;
            const float roomX = static_cast<float>(std::max<LONG>(1, client.right - cardW));
            const float roomY = static_cast<float>(std::max<LONG>(1, client.bottom - cardH));
            if (grab != Grab::None) {
                const LONG left = resizing ? (fromLeft ? held.right - cardW : held.left) : held.left + moved.x;
                const LONG top = resizing ? (fromTop ? held.bottom - cardH : held.top) : held.top + moved.y;
                settings.x = static_cast<float>(left - origin.x) / roomX;
                settings.y = static_cast<float>(top - origin.y) / roomY;
                if (resizing) {
                    settings.x = std::clamp(settings.x, 0.0f, 1.0f);
                    settings.y = std::clamp(settings.y, 0.0f, 1.0f);
                } else {
                    settings.x = SnapOverlay(settings.x, roomX, 28.0f * screen);
                    settings.y = SnapOverlay(settings.y, roomY, 28.0f * screen);
                }
                changed = true;
                std::lock_guard lock(mutex_);
                settings_.x = settings.x;
                settings_.y = settings.y;
                settings_.size = settings.size;
            } else if (changed) {
                changed = false;
                std::lock_guard lock(mutex_);
                unsaved_ = true;
                changedAt_ = now;
            }
            const int slide = editing ? 0 : static_cast<int>(std::lround((1.0f - visible) * 12.0f * screen)) * (settings.y > 0.5f ? 1 : -1);
            const POINT at{origin.x + std::lround(settings.x * roomX), origin.y + std::lround(settings.y * roomY) + slide};
            window.Show(image, {at.x - image.pad, at.y - image.pad}, editing ? 1.0f : visible * visible * (3.0f - 2.0f * visible));

            if (!editing) hintWindow.Hide();
            else if (hintCard.DrawHint(Wide(Tr("Drag the card to move it. Drag a corner to resize it.")), Wide(Tr("Done")), screen, hint)) {
                // At the top, or at the bottom while the card is up there.
                const int edge = static_cast<int>(std::lround(40.0f * screen));
                const bool top = at.y > origin.y + edge * 2 + hint.height;
                hintWindow.SetInteractive(true);
                hintWindow.Show(hint, {origin.x + (client.right - hint.width) / 2,
                                       top ? origin.y + edge : origin.y + client.bottom - hint.height - edge}, 1.0f);
            }
            pause = visible < 1.0f || editing ? 16ms : image.moving ? 33ms : 60ms;
        }
    }
    if (SUCCEEDED(apartment)) CoUninitialize();
}

}  // namespace rs::app
