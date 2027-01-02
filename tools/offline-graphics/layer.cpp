// RocketSwap Offline Graphics. Rocket League loads this as d3d11.dll when it was started
// without its anti-cheat, and it draws the UE3 Ray Marched effects before the HUD.
// With the anti-cheat on it only passes calls through and changes nothing.
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <tlhelp32.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#include "effects.h"

extern "C" __declspec(dllexport) const char RocketSwapOfflineGraphics[] = "RocketSwap Offline Graphics 1";

namespace offline {
namespace {
namespace fs = std::filesystem;

HMODULE System() {
    static const HMODULE module = [] {
        wchar_t folder[MAX_PATH]{};
        GetSystemDirectoryW(folder, MAX_PATH);
        return LoadLibraryW((std::wstring(folder) + L"\\d3d11.dll").c_str());
    }();
    return module;
}

// Windows' own function, read from the file's export list. GetProcAddress can't be used for this: overlays
// like Epic's answer it with their function, which calls this file again and never ends.
FARPROC Real(const char* name) {
    const auto module = System();
    const auto base = reinterpret_cast<const BYTE*>(module);
    if (!base) return nullptr;
    const auto& headers = *reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& list = headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const auto& exports = *reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + list.VirtualAddress);
    const auto names = reinterpret_cast<const DWORD*>(base + exports.AddressOfNames);
    const auto places = reinterpret_cast<const WORD*>(base + exports.AddressOfNameOrdinals);
    const auto code = reinterpret_cast<const DWORD*>(base + exports.AddressOfFunctions);
    for (DWORD i = 0; i < exports.NumberOfNames; ++i) {
        if (std::strcmp(reinterpret_cast<const char*>(base + names[i]), name) != 0) continue;
        const DWORD at = code[places[i]];
        // an address inside the list is only a note that another file has the function
        if (at >= list.VirtualAddress && at < list.VirtualAddress + list.Size) return GetProcAddress(module, name);
        return reinterpret_cast<FARPROC>(const_cast<BYTE*>(base) + at);
    }
    return nullptr;
}

fs::path Folder() {
    wchar_t local[32768]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768)) return {};
    return fs::path(local) / L"RocketSwapRS/OfflineGraphics";
}

// Only the official start without anti-cheat counts. Its programs run first when it is on.
bool Allowed() {
    static const bool allowed = [] {
        for (const wchar_t* name : {L"EasyAntiCheat_x64.dll", L"EasyAntiCheat_EOS_x64.dll", L"EasyAntiCheat.dll"})
            if (GetModuleHandleW(name)) return false;
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return false;
        bool found = false;
        PROCESSENTRY32W entry{sizeof(entry)};
        for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry))
            for (const wchar_t* name : {L"RocketLeague_EAC.exe", L"EasyAntiCheat_EOS.exe", L"EasyAntiCheat.exe"})
                found |= _wcsicmp(entry.szExeFile, name) == 0;
        CloseHandle(snapshot);
        return !found;
    }();
    return allowed;
}

// Gives the name d3d11.dll free again right after the game loaded this file, so a later
// start with the anti-cheat never finds it. Windows keeps the loaded copy working.
void Park() {
    static const bool once = [] {
        HMODULE self = nullptr;
        wchar_t path[32768]{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&RocketSwapOfflineGraphics), &self) ||
            !GetModuleFileNameW(self, path, 32768)) return false;
        const auto parked = fs::path(path).parent_path() / L"RocketSwap.OfflineGraphics.dll";
        return MoveFileExW(path, parked.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }();
    (void)once;
}

void Log(const char* format, ...) {
    static FILE* file = [] {
        std::error_code ec; fs::create_directories(Folder(), ec);
        return _wfsopen((Folder() / L"layer.log").c_str(), L"w", _SH_DENYWR);
    }();
    static int lines = 0;
    if (!file || ++lines > 4000) return;
    fprintf(file, "%10.3f ", static_cast<double>(GetTickCount64() % 100000000) / 1000.0);
    va_list list; va_start(list, format); vfprintf(file, format, list); va_end(list);
    fputc('\n', file); fflush(file);
}

// A note that the game is starting with the effects. It only stays when the game closes before its
// first pictures, and then RocketSwap tells the player.
void Starting(bool now) {
    std::error_code ec; const auto note = Folder() / L"starting";
    if (now) std::ofstream(note) << "1"; else fs::remove(note, ec);
}

struct DepthUse { ID3D11Resource* resource; D3D11_TEXTURE2D_DESC desc; UINT draws; UINT most; ID3D11Resource* light; };
// Upscaling: the game draws smaller, its last step is drawn once more in that size, and the effects turn it into the whole picture.
struct Reduced {
    bool on = false, picture = false;                       // on: this picture is drawn that way. picture: the small one is ready
    UINT width = 0, height = 0, misses = 0, step = 0;       // what the game used for its scene in the last picture
    float moveX = 0, moveY = 0;
    D3D11_VIEWPORT view{}; bool known = false, moved = false;   // the game's own, and whether ours is set instead
    ComPtr<ID3D11Texture2D> image; ComPtr<ID3D11RenderTargetView> target; DXGI_FORMAT format{};
};
struct Probe { ComPtr<ID3D11Buffer> staging; UINT slot = 0, size = 0, draw = 0; bool waiting = false; };

// Stays until the very end of the game: when Windows closes it, the graphics files can be gone before this one.
struct State {
    ID3D11DeviceContext* context = nullptr;   // the game's, alive as long as its device
    IDXGISwapChain* chain = nullptr;
    ID3D11Resource* screen = nullptr;         // only compared, never used after a resize
    UINT width = 0, height = 0;
    DXGI_FORMAT format{};
    std::vector<DepthUse> depths;
    size_t depth = SIZE_MAX;                  // index of the depth in use
    bool onScreen = false, finished = false, inside = false, broken = false, fsrTold = false;
    UINT screenDraws = 0, sceneDraws = 0, lastPicture = 0, pictureAt = 1;
    UINT64 frame = 0, drawn = 0;
    Effects effects;
    RayTracer tracer; bool rays = false, rayTried = false, tracerBroken = false, inLight = false; ULONGLONG lastScene = 0;   // rays: picked when the game started
    Options options; Reduced reduced;
    Surfaces surfaces; bool noSurfaces = false, surfacesKnown = false; Flames flames; bool noFlames = false;
    fs::file_time_type optionsTime{};
    ComPtr<ID3D11Texture2D> saved; UINT savedDraws = 0;     // depth from before the game cleared it
    CameraSource camera; UINT cameraSlot = 0, cameraDraw = 0, cameraMisses = 0;
    ComPtr<ID3D11Buffer> cameraNow; bool cameraFresh = false;
    std::array<Probe, 24> probes;
    bool compare = false, keyDown = false, capture = false, captured = false;
    UINT moved = 0;
    std::string trace; bool tracing = false; UINT traceDraws = 0;
};
State& g = *new State;

using SetTargetsFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
using SetTargetsWritesFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*, UINT, UINT, ID3D11UnorderedAccessView* const*, const UINT*);
using ClearDepthFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11DepthStencilView*, UINT, FLOAT, UINT8);
using DrawFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT);
using DrawIndexedFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, INT);
using DrawInstancedFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT, UINT);
using DrawIndexedInstancedFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT, INT, UINT);
using SetViewsFn = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, const D3D11_VIEWPORT*);
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using MakeShaderFn = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11DeviceChild**);
using ResizeFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

// Windows keeps changing the draw functions in the context's own table. The context gets a table of
// ours instead, and every call looks up what Windows uses at that moment. Slot -1 points to its table.
template <class T> T Real(void* object, int slot) {
    return reinterpret_cast<T>(static_cast<void**>((*static_cast<void***>(object))[-1])[slot]);
}

void Trace(const char* format, ...) {
    if (!g.tracing) return;
    char text[400]; va_list list; va_start(list, format); vsnprintf(text, sizeof text, format, list); va_end(list);
    if (g.traceDraws) { char draws[40]; snprintf(draws, sizeof draws, "   %u draws\n", g.traceDraws); g.trace += draws; g.traceDraws = 0; }
    if (g.trace.size() < 400000) { g.trace += text; g.trace += '\n'; }
}

void ReadOptions() {
    std::error_code ec;
    const auto path = Folder() / L"settings.ini";
    const auto time = fs::last_write_time(path, ec);
    if (ec || time == g.optionsTime) return;
    g.optionsTime = time;
    Options read; std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const auto cut = line.find('=');
        if (cut == std::string::npos) continue;
        const std::string name = line.substr(0, cut); const float value = strtof(line.c_str() + cut + 1, nullptr);
        if (name == "key" && value >= 1.0f && value < 255.0f) read.key = static_cast<int>(value);
        if (!(value >= 0.0f && value <= 4.0f)) continue;
        if (name == "enabled") read.enabled = value != 0.0f; else if (name == "quality") read.quality = static_cast<int>(value);
        else if (name == "upscale") read.upscale = static_cast<int>(value);
        else if (name == "light") read.light = value; else if (name == "shade") read.shade = value;
        else if (name == "reflections") read.reflections = value; else if (name == "haze") read.haze = value;
        else if (name == "beams") read.beams = value; else if (name == "glow") read.glow = value;
        else if (name == "grade") read.grade = value; else if (name == "sharpness") read.sharpness = value;
        else if (name == "saturation") read.saturation = value; else if (name == "contrast") read.contrast = value;
        else if (name == "exposure") read.exposure = value;
    }
    g.options = read;
}

// ---------------------------------------------------------------- captures, to tune the look afterwards
void Save(const fs::path& path, ID3D11Texture2D* texture) {
    if (!texture) return;
    ComPtr<ID3D11Device> device; g.context->GetDevice(&device);
    D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.MiscFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging; D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return;
    g.context->CopyResource(staging.Get(), texture);
    if (FAILED(g.context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return;
    std::ofstream out(path, std::ios::binary);
    const UINT head[4] = {desc.Width, desc.Height, static_cast<UINT>(desc.Format), 4};
    out.write(reinterpret_cast<const char*>(head), sizeof head);
    const UINT bytes = desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : desc.Format == DXGI_FORMAT_R32G32B32A32_FLOAT ? 16 : 4;
    for (UINT y = 0; y < desc.Height; ++y) out.write(static_cast<const char*>(map.pData) + y * map.RowPitch, desc.Width * bytes);
    g.context->Unmap(staging.Get(), 0);
}

void Capture(ID3D11Texture2D* screen) {
    SYSTEMTIME t{}; GetLocalTime(&t); wchar_t name[40]; swprintf_s(name, L"capture-%02u%02u%02u", t.wHour, t.wMinute, t.wSecond);
    const auto folder = Folder() / name; std::error_code ec; fs::create_directories(folder, ec);
    Save(folder / L"before.raw", g.effects.PictureBefore()); Save(folder / L"after.raw", screen); Save(folder / L"distance.raw", g.effects.DistanceImage());
    Save(folder / L"shine.raw", g.effects.ShineImage()); Save(folder / L"fake.raw", g.effects.FakeImage()); Save(folder / L"mirror.raw", g.effects.MirrorImage());
    Save(folder / L"light.raw", g.effects.LightImage()); Save(folder / L"moving.raw", g.effects.MovingImage());
    for (const auto& [file, image] : g.surfaces.All()) Save(folder / file, image);
    Save(folder / L"flames.raw", g.flames.Image());
    std::ofstream(folder / L"frame.txt") << g.trace;
    std::ofstream info(folder / L"info.txt");
    info << "camera=" << g.camera.known << " slot=" << g.cameraSlot << " at=" << g.camera.at << " flipped=" << g.camera.flipped << " position=" << g.camera.position
         << " tanX=" << g.camera.tanX << " tanY=" << g.camera.tanY << " scale=" << g.camera.scale << " offset=" << g.camera.offset
         << "\nmilliseconds=" << g.effects.Milliseconds() << "\nrays=" << (g.tracer.Ready() ? g.tracer.Report() : "off") << "\nmaterials=" << g.surfaces.Report() << "\nflames=" << g.flames.Report() << g.flames.Error() << "\n";
    Log("captured");
}

// ---------------------------------------------------------------- the game's camera
void CopyCamera(UINT draw) {
    ID3D11DeviceContext* context = g.context;
    if (g.camera.known) {
        if (draw != g.cameraDraw) return;
        ComPtr<ID3D11Buffer> buffer; context->VSGetConstantBuffers(g.cameraSlot, 1, &buffer);
        if (!buffer) return;
        D3D11_BUFFER_DESC desc{}, mine{}; buffer->GetDesc(&desc);
        if (g.cameraNow) g.cameraNow->GetDesc(&mine);
        if (mine.ByteWidth != desc.ByteWidth) {
            ComPtr<ID3D11Device> device; context->GetDevice(&device);
            const CD3D11_BUFFER_DESC raw(desc.ByteWidth, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS);
            if (FAILED(device->CreateBuffer(&raw, nullptr, g.cameraNow.ReleaseAndGetAddressOf()))) return;
        }
        context->CopyResource(g.cameraNow.Get(), buffer.Get());
        g.cameraFresh = true;
    }
    // Look for it, or check now and then that it is still there.
    const bool search = !g.camera.known && (draw == 8 || draw == 30 || draw == 100 || draw == 300);
    if (!search && !(g.camera.known && g.frame % 16 == 0)) return;
    for (UINT slot = g.camera.known ? g.cameraSlot : 0; slot < (g.camera.known ? g.cameraSlot + 1 : 4); ++slot) {
        ComPtr<ID3D11Buffer> buffer; context->VSGetConstantBuffers(slot, 1, &buffer);
        if (!buffer) continue;
        D3D11_BUFFER_DESC desc{}; buffer->GetDesc(&desc);
        Probe* probe = nullptr;
        for (auto& p : g.probes) if (!p.waiting) { probe = &p; break; }
        if (!probe || desc.ByteWidth > 65536) continue;
        if (!probe->staging || probe->size != desc.ByteWidth) {
            ComPtr<ID3D11Device> device; context->GetDevice(&device);
            const CD3D11_BUFFER_DESC staging(desc.ByteWidth, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
            if (FAILED(device->CreateBuffer(&staging, nullptr, probe->staging.ReleaseAndGetAddressOf()))) continue;
            probe->size = desc.ByteWidth;
        }
        context->CopyResource(probe->staging.Get(), buffer.Get());
        probe->slot = slot; probe->draw = draw; probe->waiting = true;
    }
}

void ReadProbes() {
    const float aspect = g.height ? static_cast<float>(g.width) / static_cast<float>(g.height) : 1.0f;
    for (auto& probe : g.probes) {
        if (!probe.waiting) continue;
        D3D11_MAPPED_SUBRESOURCE map{};
        const HRESULT hr = g.context->Map(probe.staging.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING) continue;
        probe.waiting = false;
        if (FAILED(hr)) continue;
        CameraSource found;
        const bool ok = FindCamera(static_cast<const float*>(map.pData), std::min(probe.size, 4096u) / 4, aspect, found);
        g.context->Unmap(probe.staging.Get(), 0);
        if (ok && (!g.camera.known || (probe.slot == g.cameraSlot && probe.draw == g.cameraDraw))) {
            if (!g.camera.known || found.at != g.camera.at) {
                Log("camera found: slot %u, byte %u, flipped %d, position %u, tan %.4f %.4f, depth %.6f %.4f, draw %u", probe.slot, found.at, found.flipped,
                    found.position, found.tanX, found.tanY, found.scale, found.offset, probe.draw);
                g.effects.Forget();
            }
            g.camera = found; g.cameraSlot = probe.slot; g.cameraDraw = probe.draw; g.cameraMisses = 0;
        } else if (!ok && g.camera.known && ++g.cameraMisses > 40) {
            Log("camera lost"); g.camera.known = false; g.cameraMisses = 0;
        }
    }
}

// ---------------------------------------------------------------- upscaling
// Every picture is moved by another part of a pixel, so together they know more than one of them.
float Halton(UINT index, UINT base) {
    float part = 1.0f, sum = 0.0f;
    for (; index; index /= base) { part /= static_cast<float>(base); sum += part * static_cast<float>(index % base); }
    return sum;
}

// A step that covers the whole scene and reads an image of it, like fog. It isn't a thing in the arena, so it stays where it is.
bool CoversAll(UINT count) {
    if (count > 6) return false;
    ComPtr<ID3D11DepthStencilState> depth; UINT reference = 0; g.context->OMGetDepthStencilState(&depth, &reference);
    if (!depth) return false;
    D3D11_DEPTH_STENCIL_DESC desc{}; depth->GetDesc(&desc);
    return !desc.DepthEnable || (desc.DepthFunc == D3D11_COMPARISON_ALWAYS && desc.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ZERO);
}

void Shift(bool move) {
    auto& s = g.reduced;
    if (!s.known || move == s.moved) return;
    D3D11_VIEWPORT view = s.view;
    if (move) { view.TopLeftX += s.moveX; view.TopLeftY += s.moveY; }
    Real<SetViewsFn>(g.context, 44)(g.context, 1, &view); s.moved = move;
}

// The size the game draws its scene in, when it is smaller than the window. With upscaling on Native it is just as big,
// and the last few pictures still smooth its edges.
void Measure() {
    auto& s = g.reduced;
    const float most = g.options.upscale ? g.width + 0.5f : g.width * 0.985f;
    const bool smaller = s.known && s.view.TopLeftX == 0 && s.view.TopLeftY == 0 && s.view.Width < most && s.view.Width >= g.width * 0.3f &&
                         std::abs(s.view.Width / s.view.Height - static_cast<float>(g.width) / g.height) < 0.03f;
    const UINT width = smaller ? static_cast<UINT>(s.view.Width + 0.5f) : 0, height = smaller ? static_cast<UINT>(s.view.Height + 0.5f) : 0;
    if (width == s.width && height == s.height) return;
    s.width = width; s.height = height; s.on = s.picture = false; s.misses = 0; Shift(false);
    if (width) Log("the scene is drawn in %ux%u%s", width, height, g.options.upscale ? "" : ", without upscaling");
}

// Draws the game's last step once more, in the size of the scene. The game's own one still follows, in case something goes wrong.
void DrawSmall(const RayTracer::Call& call) {
    auto& s = g.reduced; auto* c = g.context;
    ID3D11RenderTargetView* before[8]{}; ComPtr<ID3D11DepthStencilView> depth; c->OMGetRenderTargets(8, before, &depth);
    D3D11_RENDER_TARGET_VIEW_DESC view{}; if (before[0]) before[0]->GetDesc(&view);
    D3D11_TEXTURE2D_DESC have{}; if (s.image) s.image->GetDesc(&have);
    if (before[0] && (have.Width != s.width || have.Height != s.height || s.format != view.Format)) {
        DXGI_FORMAT family = view.Format;
        if (family == DXGI_FORMAT_R8G8B8A8_UNORM || family == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) family = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        else if (family == DXGI_FORMAT_B8G8R8A8_UNORM || family == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) family = DXGI_FORMAT_B8G8R8A8_TYPELESS;
        else if (family == DXGI_FORMAT_R10G10B10A2_UNORM) family = DXGI_FORMAT_R10G10B10A2_TYPELESS;
        ComPtr<ID3D11Device> device; c->GetDevice(&device); s.image.Reset(); s.target.Reset(); s.format = view.Format;
        const CD3D11_TEXTURE2D_DESC desc(family, s.width, s.height, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
        const CD3D11_RENDER_TARGET_VIEW_DESC write(D3D11_RTV_DIMENSION_TEXTURE2D, view.Format);
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &s.image)) || FAILED(device->CreateRenderTargetView(s.image.Get(), &write, &s.target))) s.target.Reset();
    }
    if (s.target) {
        const D3D11_VIEWPORT part{0, 0, static_cast<float>(s.width), static_cast<float>(s.height), 0, 1};
        D3D11_VIEWPORT views[16]{}; UINT count = 16; c->RSGetViewports(&count, views);
        c->OMSetRenderTargets(1, s.target.GetAddressOf(), nullptr); c->RSSetViewports(1, &part);
        call.Repeat(c);
        c->OMSetRenderTargets(8, before, depth.Get()); c->RSSetViewports(count, views);
        s.picture = true;
    }
    for (auto* target : before) if (target) target->Release();
}

// After every picture: whether the next one is drawn for upscaling, and where its pixels are.
void NextSmall() {
    auto& s = g.reduced; Shift(false);
    if (s.on && !s.picture && g.sceneDraws >= 40 && ++s.misses == 60) Log("no upscaling: the game's last step wasn't found");
    if (s.picture) s.misses = 0;
    s.on = g.options.upscale && g.options.enabled && !g.broken && !g.compare && s.width && s.misses < 60 && g.camera.known && g.cameraFresh;
    if (g.options.upscale && !s.width && g.drawn == 200) Log("no upscaling: the size of the game's scene is not known");
    s.picture = false; s.moveX = s.moveY = 0;
    if (!s.on) return;
    const float ratio = static_cast<float>(g.width) / static_cast<float>(s.width);
    s.step = s.step % std::clamp(static_cast<UINT>(8.0f * ratio * ratio + 0.5f), 8u, 72u) + 1;
    s.moveX = Halton(s.step, 2) - 0.5f; s.moveY = Halton(s.step, 3) - 0.5f;
}

// ---------------------------------------------------------------- drawing the effects
bool Ready() {
    return g.chain && !g.broken && g.options.enabled && !g.compare && !g.finished && g.sceneDraws >= 40;
}

void DrawEffectsInner(bool beforeHud) {
    size_t best = SIZE_MAX; UINT most = 0;
    for (size_t i = 0; i < g.depths.size(); ++i) if (g.depths[i].most > most) { most = g.depths[i].most; best = i; }
    if (best == SIZE_MAX) return;
    ComPtr<ID3D11Texture2D> depth, screen, light;
    if (g.saved && g.savedDraws == most && g.depths[best].draws < most) depth = g.saved;
    else if (FAILED(g.depths[best].resource->QueryInterface(IID_PPV_ARGS(&depth)))) return;
    if (FAILED(g.chain->GetBuffer(0, IID_PPV_ARGS(&screen)))) return;
    if (g.depths[best].light) g.depths[best].light->QueryInterface(IID_PPV_ARGS(&light));
    if (!g.cameraFresh && g.camera.known) g.effects.Forget();
    Drawing drawing{g.reduced.width, g.reduced.height, g.reduced.moveX, g.reduced.moveY, nullptr};
    if (g.reduced.on) {
        if (!g.reduced.picture) return;             // one picture without effects, the next one knows better
        drawing.window = screen.Get();
    }
    Surfaces::Images surfaces{};
    const bool known = !g.noSurfaces && g.surfaces.Finish(g.context, g.depths[best].desc.Width, g.depths[best].desc.Height, surfaces);
    if (known != g.surfacesKnown) { g.surfacesKnown = known; Log(known ? "the materials say what reflects, %u things do" : "the materials say nothing (%u): %s", g.surfaces.Measured(), g.surfaces.Error().c_str()); }
    if (!g.effects.Render(g.context, g.reduced.on ? g.reduced.image.Get() : screen.Get(), depth.Get(), light.Get(), g.cameraFresh ? g.cameraNow.Get() : nullptr, g.camera, g.options, &g.tracer, drawing, known ? &surfaces : nullptr, g.noFlames ? nullptr : &g.flames)) {
        g.broken = true; Log("effects stopped: %s", g.effects.Error().c_str());
        return;
    }
    if (++g.drawn == 1) Log("effects run: %ux%u, picture format %d, depth %ux%u format %d, %u draws, light values: %s, before the HUD: %s", g.width, g.height, g.format,
                            g.depths[best].desc.Width, g.depths[best].desc.Height, g.depths[best].desc.Format, most, g.effects.LightImage() ? "yes" : "no", beforeHud ? "yes" : "no");
    if (!g.fsrTold && !g.effects.FsrError().empty()) { g.fsrTold = true; Log("no FSR 3, RocketSwap's own upscaling instead: %s", g.effects.FsrError().c_str()); }
    if (g.rays && g.rayTried && !g.tracer.Ready()) { g.rays = false; Log("ray tracing stopped: %s", g.tracer.Error().c_str()); }
    if (g.drawn == 100 || g.drawn == 300 || g.drawn == 600 || g.drawn % 1800 == 0) Log("effects take %.2f ms%s%s, see-through: %s%s", g.effects.Milliseconds(), g.rays ? ", rays: " : "", g.rays ? g.tracer.Report().c_str() : "", g.flames.Report().c_str(), g.flames.Error().c_str());
    if (g.capture && g.tracing) { Capture(screen.Get()); g.captured = true; }
}

// A mistake in here must never close the game.
void DrawEffects(bool beforeHud) {
    g.finished = true; g.inside = true;
    __try { DrawEffectsInner(beforeHud); } __except (EXCEPTION_EXECUTE_HANDLER) { g.broken = true; Log("effects stopped after error 0x%08lx", GetExceptionCode()); }
    g.inside = false;
}

void Targets(UINT count, ID3D11RenderTargetView* const* views, ID3D11DepthStencilView* depth) {
    g.onScreen = g.inLight = false; g.depth = SIZE_MAX; g.surfaces.Leave(g.context);
    ComPtr<ID3D11Resource> target;
    if (count && count <= 8 && views && views[0]) { views[0]->GetResource(&target); g.onScreen = target.Get() == g.screen; }
    if (depth) {
        ComPtr<ID3D11Resource> resource; depth->GetResource(&resource);
        for (size_t i = 0; i < g.depths.size(); ++i) if (g.depths[i].resource == resource.Get()) { g.depth = i; break; }
        if (g.depth == SIZE_MAX) {
            ComPtr<ID3D11Texture2D> texture; D3D11_TEXTURE2D_DESC desc{};
            if (SUCCEEDED(resource.As(&texture))) texture->GetDesc(&desc);
            // The scene can be drawn smaller than the window, with the same shape.
            const bool shape = desc.Height && g.height && desc.ArraySize == 1 && desc.Width * 2.1f >= g.width &&
                               std::abs(static_cast<float>(desc.Width) / desc.Height - static_cast<float>(g.width) / g.height) < 0.02f;
            if (shape) { g.depths.push_back({resource.Get(), desc, 0, 0, nullptr}); g.depth = g.depths.size() - 1; }
        }
    }
    // The scene is first drawn with real light values, which can be brighter than white.
    if (g.depth != SIZE_MAX && target && !g.onScreen && !g.depths[g.depth].light) {
        ComPtr<ID3D11Texture2D> texture; D3D11_TEXTURE2D_DESC desc{};
        if (SUCCEEDED(target.As(&texture))) texture->GetDesc(&desc);
        if (desc.Width == g.depths[g.depth].desc.Width && desc.Height == g.depths[g.depth].desc.Height &&
            (desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT || desc.Format == DXGI_FORMAT_R11G11B10_FLOAT || desc.Format == DXGI_FORMAT_R32G32B32A32_FLOAT))
            g.depths[g.depth].light = target.Get();
    }
    g.inLight = g.depth != SIZE_MAX && target && g.depths[g.depth].light == target.Get();
    if (g.tracing) {
        D3D11_TEXTURE2D_DESC a{}, b{}; ComPtr<ID3D11Texture2D> t;
        if (target && SUCCEEDED(target.As(&t))) t->GetDesc(&a);
        if (depth) { ComPtr<ID3D11Resource> r; depth->GetResource(&r); ComPtr<ID3D11Texture2D> d; if (SUCCEEDED(r.As(&d))) d->GetDesc(&b);
                     Trace("targets %u: %p %ux%u format %d x%u%s, depth %p %ux%u format %d x%u", count, target.Get(), a.Width, a.Height, a.Format, a.SampleDesc.Count, g.onScreen ? " SCREEN" : "", r.Get(), b.Width, b.Height, b.Format, b.SampleDesc.Count); }
        else Trace("targets %u: %p %ux%u format %d x%u%s", count, target.Get(), a.Width, a.Height, a.Format, a.SampleDesc.Count, g.onScreen ? " SCREEN" : "");
    }
}

// Tells the finished picture from the HUD: one or two triangles over the whole screen, not see-through,
// that show an image of the scene.
bool IsPicture(UINT count) {
    if (count < 3 || count > 6) return false;
    D3D11_VIEWPORT view{}; UINT views = 1; g.context->RSGetViewports(&views, &view);
    if (!views || view.Width < g.width * 0.98f || view.Height < g.height * 0.98f) return false;
    ComPtr<ID3D11BlendState> blend; float factor[4]; UINT mask = 0; g.context->OMGetBlendState(&blend, factor, &mask);
    if (blend) { D3D11_BLEND_DESC desc{}; blend->GetDesc(&desc); if (desc.RenderTarget[0].BlendEnable) return false; }
    ComPtr<ID3D11ShaderResourceView> images[4]; g.context->PSGetShaderResources(0, 4, images[0].GetAddressOf());
    for (auto& image : images) {
        if (!image) continue;
        ComPtr<ID3D11Resource> resource; image->GetResource(&resource);
        ComPtr<ID3D11Texture2D> texture; if (FAILED(resource.As(&texture))) continue;
        D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
        if ((desc.BindFlags & D3D11_BIND_RENDER_TARGET) && desc.Width * 2.1f >= g.width && desc.Height * 2.1f >= g.height) return true;
    }
    return false;
}

// Hands a draw of the scene to ray tracing. A mistake in there only ends the ray tracing.
void Collect(const RayTracer::Call& call) {
    g.inside = true; Shift(false);
    __try { g.tracer.Draw(call); } __except (EXCEPTION_EXECUTE_HANDLER) { g.rays = false; g.tracerBroken = true; Log("ray tracing stopped after error 0x%08lx", GetExceptionCode()); }
    g.inside = false;
}

// Looks at what the game draws with, before and after a draw of the scene. A mistake in there only ends the reflections by material.
void Material(const RayTracer::Call* drawn) {
    g.inside = true;
    __try { if (drawn) g.surfaces.After(g.context, *drawn); else g.surfaces.Before(g.context); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g.noSurfaces = true; g.surfaces.Targets(); Log("materials stopped after error 0x%08lx", GetExceptionCode()); }
    g.inside = false;
}

// The same for flames, smoke and everything else that is see-through.
void Burn(const RayTracer::Call& drawn) {
    g.inside = true;
    __try { g.flames.Draw(g.context, drawn, g.surfaces.Adds()); } __except (EXCEPTION_EXECUTE_HANDLER) { g.noFlames = true; Log("flames in puddles stopped after error 0x%08lx", GetExceptionCode()); }
    g.inside = false;
}

void BeforeDraw(const RayTracer::Call& call) {
    const UINT count = call.count;
    if (g.tracing) ++g.traceDraws;
    if (g.onScreen) {
        // The HUD starts right after the last picture. Where that was is known from the frame before.
        if (g.sceneDraws < 40) return;
        Shift(false);
        if (++g.screenDraws == g.pictureAt + 1 && Ready()) DrawEffects(true);
        if (g.screenDraws <= 24 && IsPicture(count)) {
            g.lastPicture = g.screenDraws;
            if (g.reduced.on && !g.compare && g.screenDraws == g.pictureAt) { g.inside = true; DrawSmall(call); g.inside = false; }
        }
    } else if (g.depth != SIZE_MAX) {
        auto& use = g.depths[g.depth];
        use.most = std::max(use.most, ++use.draws);
        CopyCamera(++g.sceneDraws);
        if (g.sceneDraws == g.cameraDraw) Measure();
        if (g.tracer.Ready() && g.inLight && g.camera.known && !g.finished && !g.compare && !g.tracerBroken && g.options.enabled) Collect(call);
        if (g.reduced.on) Shift(!CoversAll(count) && g.reduced.view.Width == static_cast<float>(g.reduced.width));
        if (g.inLight && !g.noSurfaces && !g.finished && !g.compare && !g.broken && g.options.enabled) Material(nullptr);
    } else if (g.reduced.moved) {
        Shift(false);
    }
}

bool Mine(ID3D11DeviceContext* context) { return context == g.context && !g.inside; }

void HookWindow(IDXGISwapChain* chain);

// Looks whether the game draws into a window, which also tells its device from those of overlays.
void FindWindowOf(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* views) {
    if (g.inside || !count || count > 8 || !views || !views[0]) return;
    ComPtr<ID3D11Resource> target; views[0]->GetResource(&target);
    if (context == g.context && target.Get() == g.screen) return;
    ComPtr<IDXGIObject> object; ComPtr<IDXGISwapChain> chain;
    if (FAILED(target.As(&object)) || FAILED(object->GetParent(IID_PPV_ARGS(&chain)))) return;
    ComPtr<ID3D11Texture2D> texture; D3D11_TEXTURE2D_DESC size{};
    if (FAILED(target.As(&texture))) return;
    texture->GetDesc(&size);
    if (size.Width < 320 || size.Height < 200) return;
    HookWindow(chain.Get());
    if (context == g.context) return;
    if (g.context) Log("the game draws with another device now");
    g.context = context; g.chain = nullptr; g.screen = nullptr; g.width = g.height = 0; g.depths.clear();
    g.saved.Reset(); g.cameraNow.Reset(); g.cameraFresh = false; for (auto& probe : g.probes) probe = {};   // they belong to the other device
    g.effects.Forget(); g.tracer.Stop(); g.rayTried = false; g.reduced = {}; g.surfaces = {}; g.flames = {};
}

void STDMETHODCALLTYPE SetTargets(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d) {
    Real<SetTargetsFn>(c, 33)(c, n, v, d); FindWindowOf(c, n, v); if (Mine(c)) Targets(n, v, d);
}
void STDMETHODCALLTYPE SetTargetsWrites(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d, UINT s, UINT k, ID3D11UnorderedAccessView* const* w, const UINT* i) {
    Real<SetTargetsWritesFn>(c, 34)(c, n, v, d, s, k, w, i); if (n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL) FindWindowOf(c, n, v); if (Mine(c) && n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL) Targets(n, v, d);
}
void STDMETHODCALLTYPE SetViews(ID3D11DeviceContext* c, UINT n, const D3D11_VIEWPORT* v) {
    if (Mine(c)) {
        auto& s = g.reduced; s.moved = false; s.known = n == 1 && v;
        // Something that saved ours and puts it back means the game's.
        if (s.known) { s.view = *v; s.view.TopLeftX = std::round(s.view.TopLeftX); s.view.TopLeftY = std::round(s.view.TopLeftY); }
        if (s.known && g.reduced.on && (s.view.TopLeftX != v->TopLeftX || s.view.TopLeftY != v->TopLeftY)) { Real<SetViewsFn>(c, 44)(c, 1, &s.view); return; }
        s.view = s.known ? *v : D3D11_VIEWPORT{};
    }
    Real<SetViewsFn>(c, 44)(c, n, v);
}
void STDMETHODCALLTYPE ClearDepth(ID3D11DeviceContext* c, ID3D11DepthStencilView* d, UINT flags, FLOAT depth, UINT8 stencil) {
    if (Mine(c) && d && (flags & D3D11_CLEAR_DEPTH)) {
        ComPtr<ID3D11Resource> resource; d->GetResource(&resource);
        Trace("clear depth %p to %.1f", resource.Get(), depth);
        for (auto& use : g.depths) if (use.resource == resource.Get()) {
            // Some engines clear the depth again for things drawn on top; keep the real scene.
            if (use.draws >= 40 && use.draws == use.most && use.draws > g.savedDraws && use.desc.SampleDesc.Count == 1) {
                D3D11_TEXTURE2D_DESC have{}; if (g.saved) g.saved->GetDesc(&have);
                if (have.Width != use.desc.Width || have.Height != use.desc.Height || have.Format != use.desc.Format) {
                    ComPtr<ID3D11Device> device; c->GetDevice(&device); g.saved.Reset();
                    if (FAILED(device->CreateTexture2D(&use.desc, nullptr, &g.saved))) g.saved.Reset();
                }
                if (g.saved) { c->CopyResource(g.saved.Get(), use.resource); g.savedDraws = use.draws; }
            }
            use.draws = 0;
        }
    }
    Real<ClearDepthFn>(c, 53)(c, d, flags, depth, stencil);
}
// Around each of the game's draws.
template <class T> void Around(ID3D11DeviceContext* c, const RayTracer::Call& call, T draw) {
    const bool mine = Mine(c);
    if (mine) BeforeDraw(call);
    draw();
    if (mine && g.surfaces.Again()) Material(&call);
    if (mine && g.surfaces.Glows() && !g.noFlames) Burn(call);
}
void STDMETHODCALLTYPE Draw(ID3D11DeviceContext* c, UINT n, UINT s) { Around(c, {n, 0, s, 0, 0, false}, [&] { Real<DrawFn>(c, 13)(c, n, s); }); }
void STDMETHODCALLTYPE DrawIndexed(ID3D11DeviceContext* c, UINT n, UINT s, INT b) { Around(c, {n, 0, s, b, 0, true}, [&] { Real<DrawIndexedFn>(c, 12)(c, n, s, b); }); }
void STDMETHODCALLTYPE DrawInstanced(ID3D11DeviceContext* c, UINT n, UINT i, UINT s, UINT f) { Around(c, {n, i, s, 0, f, false}, [&] { Real<DrawInstancedFn>(c, 21)(c, n, i, s, f); }); }
void STDMETHODCALLTYPE DrawIndexedInstanced(ID3D11DeviceContext* c, UINT n, UINT i, UINT s, INT b, UINT f) { Around(c, {n, i, s, b, f, true}, [&] { Real<DrawIndexedInstancedFn>(c, 20)(c, n, i, s, b, f); }); }

// Small jumps to the same slot of the real table, for everything that is not watched.
constexpr int slots = 256;
BYTE* Jumps() {
    static BYTE* const jumps = [] {
        auto* code = static_cast<BYTE*>(VirtualAlloc(nullptr, slots * 16, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!code) return code;
        for (int i = 0; i < slots; ++i) {
            // mov rax, [rcx]; mov rax, [rax - 8]; jmp [rax + i * 8]
            const BYTE jump[] = {0x48, 0x8B, 0x01, 0x48, 0x8B, 0x40, 0xF8, 0xFF, 0xA0};
            const int at = i * 8;
            memcpy(code + i * 16, jump, sizeof jump); memcpy(code + i * 16 + sizeof jump, &at, sizeof at);
        }
        DWORD old = 0;
        if (!VirtualProtect(code, slots * 16, PAGE_EXECUTE_READ, &old)) return static_cast<BYTE*>(nullptr);
        FlushInstructionCache(GetCurrentProcess(), code, slots * 16);
        return code;
    }();
    return jumps;
}

// Gives one object a table of ours. Only that object changes, so overlays that look up Windows' functions
// never meet ours. The table stays for as long as the game runs, an object can outlive its owner.
void** OwnTable(void* object) {
    BYTE* jumps = Jumps();
    auto** table = jumps ? static_cast<void**>(HeapAlloc(GetProcessHeap(), 0, (slots + 1) * sizeof(void*))) : nullptr;
    if (!table) return nullptr;
    *table++ = *static_cast<void***>(object);
    for (int i = 0; i < slots; ++i) table[i] = jumps + i * 16;
    return table;
}

// The game's vertex shaders say where things are, its pixel shaders what reflects. Both have to be known from the start.
HRESULT STDMETHODCALLTYPE MakeVertexShader(ID3D11Device* d, const void* code, SIZE_T size, ID3D11ClassLinkage* l, ID3D11DeviceChild** out) {
    const HRESULT hr = Real<MakeShaderFn>(d, 12)(d, code, size, l, out);
    if (SUCCEEDED(hr) && out) RayTracer::Remember(*out, code, size);
    return hr;
}
HRESULT STDMETHODCALLTYPE MakePixelShader(ID3D11Device* d, const void* code, SIZE_T size, ID3D11ClassLinkage* l, ID3D11DeviceChild** out) {
    const HRESULT hr = Real<MakeShaderFn>(d, 15)(d, code, size, l, out);
    if (SUCCEEDED(hr) && out) Surfaces::Remember(*out, code, size);
    return hr;
}
void HookDevice(ID3D11Device* device) {
    void*** object = reinterpret_cast<void***>(device);
    if ((*object)[15] == reinterpret_cast<void*>(&MakePixelShader)) return;
    auto** table = OwnTable(object);
    if (!table) { g.rays = false; return; }
    table[12] = reinterpret_cast<void*>(&MakeVertexShader);
    table[15] = reinterpret_cast<void*>(&MakePixelShader);
    InterlockedExchangePointer(reinterpret_cast<void**>(object), table);
}

bool HookContext(ID3D11DeviceContext* context) {
    void*** object = reinterpret_cast<void***>(context);
    if ((*object)[13] == reinterpret_cast<void*>(&Draw)) return true;
    auto** table = OwnTable(object);
    if (!table) return false;
    table[12] = reinterpret_cast<void*>(&DrawIndexed); table[13] = reinterpret_cast<void*>(&Draw);
    table[20] = reinterpret_cast<void*>(&DrawIndexedInstanced); table[21] = reinterpret_cast<void*>(&DrawInstanced);
    table[33] = reinterpret_cast<void*>(&SetTargets); table[34] = reinterpret_cast<void*>(&SetTargetsWrites);
    table[44] = reinterpret_cast<void*>(&SetViews); table[53] = reinterpret_cast<void*>(&ClearDepth);
    InterlockedExchangePointer(reinterpret_cast<void**>(object), table);
    return true;
}

void Keys() {
    DWORD process = 0; GetWindowThreadProcessId(GetForegroundWindow(), &process);
    const bool down = process == GetCurrentProcessId() && (GetAsyncKeyState(g.options.key) & 0x8000);
    if (down && !g.keyDown) {
        if (GetAsyncKeyState(VK_CONTROL) & 0x8000) g.capture = true;
        else { g.compare = !g.compare; g.effects.Forget(); Log("effects %s with the compare key", g.compare ? "off" : "on"); }
    }
    g.keyDown = down;
}

void BeforePresent(IDXGISwapChain* chain) {
    ComPtr<ID3D11Device> device, mine;
    if (!g.context || FAILED(chain->GetDevice(IID_PPV_ARGS(&device)))) return;
    g.context->GetDevice(&mine);
    if (device != mine) return;
    DXGI_SWAP_CHAIN_DESC desc{}; chain->GetDesc(&desc);
    if (chain != g.chain && g.chain && desc.BufferDesc.Width * desc.BufferDesc.Height < g.width * g.height) return;   // a smaller second window
    ComPtr<ID3D11Texture2D> screen;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&screen)))) return;
    D3D11_TEXTURE2D_DESC size{}; screen->GetDesc(&size);
    if (chain != g.chain || size.Width != g.width || size.Height != g.height || size.Format != g.format) {
        Log("window %ux%u, format %d, samples %u, buffers %u, effect %d", size.Width, size.Height, size.Format, size.SampleDesc.Count, desc.BufferCount, desc.SwapEffect);
        g.broken = false;
    } else if (Ready()) DrawEffects(false);          // nothing was drawn after the scene, like with a hidden HUD
    Trace("present"); 
    if (g.tracing && (!g.capture || g.captured)) { g.tracing = g.capture = g.captured = false; }
    else if (g.capture) { g.tracing = true; g.trace.clear(); g.traceDraws = 0; }         // only the picture that is saved counts, it can take a while with the effects off
    if (g.rays || (g.options.upscale && g.reduced.width) || g.tracer.Ready()) {
        if (!g.rayTried && g.camera.known) {
            g.rayTried = true; std::string why;
            if (g.tracer.Start(g.context, g.rays, why)) Log(g.rays ? "ray tracing starts" : "watching what moves");
            else if (g.rays && g.options.upscale) { Log("no ray tracing: %s (%s)", why.c_str(), g.tracer.Error().c_str()); g.rays = g.rayTried = false; }    // try again, only for what moves
            else { g.rays = false; Log("no ray tracing: %s (%s)", why.c_str(), g.tracer.Error().c_str()); }
        }
        g.tracer.Skip();                            // only when the effects didn't use them
        // a loading screen: the next arena has other shapes
        const auto time = GetTickCount64();
        if (g.sceneDraws >= 40) { if (g.lastScene && time - g.lastScene > 400) { g.tracer.Forget(); g.effects.Forget(); } g.lastScene = time; }
    }
    NextSmall();
    g.chain = chain; g.screen = screen.Get(); g.width = size.Width; g.height = size.Height; g.format = size.Format;
    g.depths.clear(); g.depth = SIZE_MAX; g.onScreen = g.finished = g.cameraFresh = g.inLight = false;
    if (g.sceneDraws >= 40) {
        const UINT at = g.lastPicture ? g.lastPicture : 1;
        if (at != g.pictureAt && ++g.moved <= 20) Log("the picture is screen draw %u of %u", at, g.screenDraws);
        g.pictureAt = at;
    }
    g.screenDraws = g.sceneDraws = g.savedDraws = g.lastPicture = 0; g.surfaces.Begin(); g.flames.Begin();
    ReadProbes(); Keys();
    if (++g.frame % 60 == 1) ReadOptions();
    if (g.frame == 120) Starting(false);
}

void GuardedPresent(IDXGISwapChain* chain) {
    g.inside = true;
    __try { BeforePresent(chain); } __except (EXCEPTION_EXECUTE_HANDLER) { if (!g.broken) Log("stopped after error 0x%08lx", GetExceptionCode()); g.broken = true; }
    g.inside = false;
}
HRESULT STDMETHODCALLTYPE Present(IDXGISwapChain* c, UINT sync, UINT flags) {
    if (!g.inside && !(flags & DXGI_PRESENT_TEST)) GuardedPresent(c);
    return Real<PresentFn>(c, 8)(c, sync, flags);
}
HRESULT STDMETHODCALLTYPE Present1(IDXGISwapChain1* c, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    if (!g.inside && !(flags & DXGI_PRESENT_TEST)) GuardedPresent(c);
    return Real<Present1Fn>(c, 22)(c, sync, flags, p);
}
HRESULT STDMETHODCALLTYPE Resize(IDXGISwapChain* c, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    if (c == g.chain) { g.screen = nullptr; g.width = g.height = 0; g.onScreen = false; g.effects.Forget(); g.reduced.width = g.reduced.height = 0; g.reduced.on = false; }
    return Real<ResizeFn>(c, 13)(c, n, w, h, f, flags);
}

void HookWindow(IDXGISwapChain* chain) {
    void*** object = reinterpret_cast<void***>(chain);
    if ((*object)[8] == reinterpret_cast<void*>(&Present)) return;
    ComPtr<IDXGISwapChain1> newer; chain->QueryInterface(IID_PPV_ARGS(&newer));
    auto** table = OwnTable(object);
    if (!table) { g.broken = true; Log("the game's window could not be watched"); return; }
    table[8] = reinterpret_cast<void*>(&Present); table[13] = reinterpret_cast<void*>(&Resize);
    if (static_cast<void*>(newer.Get()) == static_cast<void*>(chain)) table[22] = reinterpret_cast<void*>(&Present1);
    InterlockedExchangePointer(reinterpret_cast<void**>(object), table);
}

void Attach(ID3D11Device* device) {
    if (!Allowed() || !device) return;
    g.inside = true;
    __try {
        static bool hooked = false;
        if (!hooked) { hooked = true; Log("RocketSwap Offline Graphics, game started without anti-cheat"); Starting(true); ReadOptions(); g.rays = g.options.quality >= 3; }
        HookDevice(device);
        ID3D11DeviceContext* context = nullptr; device->GetImmediateContext(&context);
        // Overlays make devices too. Which one is the game's shows when it draws into a window.
        if (context) { if (!HookContext(context)) Log("the game's drawing could not be watched"); context->Release(); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g.broken = true; }
    g.inside = false;
}
}  // namespace

HRESULT WINAPI CreateDevice(IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, HMODULE software, UINT flags, const D3D_FEATURE_LEVEL* levels, UINT count,
                            UINT sdk, ID3D11Device** device, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
    Park();
    const auto real = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(Real("D3D11CreateDevice"));
    if (!real) return E_FAIL;
    const HRESULT hr = real(adapter, type, software, flags, levels, count, sdk, device, level, context);
    // The game asks with a context; overlays and probes that only look at the device are left alone.
    if (SUCCEEDED(hr) && device && context && (*device)->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0) Attach(*device);
    return hr;
}
HRESULT WINAPI CreateDeviceAndSwapChain(IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, HMODULE software, UINT flags, const D3D_FEATURE_LEVEL* levels, UINT count,
                                        UINT sdk, const DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** chain, ID3D11Device** device,
                                        D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context) {
    Park();
    const auto real = reinterpret_cast<PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN>(Real("D3D11CreateDeviceAndSwapChain"));
    if (!real) return E_FAIL;
    const HRESULT hr = real(adapter, type, software, flags, levels, count, sdk, desc, chain, device, level, context);
    if (SUCCEEDED(hr) && device && context && (*device)->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0) Attach(*device);
    return hr;
}
}  // namespace offline

// Everything else goes straight to Windows.
using Any = UINT_PTR(WINAPI*)(UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
#define PASS(name) extern "C" UINT_PTR WINAPI Pass_##name(UINT_PTR a, UINT_PTR b, UINT_PTR c, UINT_PTR d, UINT_PTR e, UINT_PTR f, UINT_PTR g, UINT_PTR h, UINT_PTR i, UINT_PTR j, UINT_PTR k, UINT_PTR l) { \
    static const auto real = reinterpret_cast<Any>(offline::Real(#name)); \
    return real ? real(a, b, c, d, e, f, g, h, i, j, k, l) : static_cast<UINT_PTR>(E_NOTIMPL); }
#include "passthrough.h"
extern "C" HRESULT WINAPI Hook_D3D11CreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE b, HMODULE c, UINT d, const D3D_FEATURE_LEVEL* e, UINT f, UINT g, ID3D11Device** h, D3D_FEATURE_LEVEL* i, ID3D11DeviceContext** j) {
    return offline::CreateDevice(a, b, c, d, e, f, g, h, i, j);
}
extern "C" HRESULT WINAPI Hook_D3D11CreateDeviceAndSwapChain(IDXGIAdapter* a, D3D_DRIVER_TYPE b, HMODULE c, UINT d, const D3D_FEATURE_LEVEL* e, UINT f, UINT g, const DXGI_SWAP_CHAIN_DESC* h, IDXGISwapChain** i, ID3D11Device** j, D3D_FEATURE_LEVEL* k, ID3D11DeviceContext** l) {
    return offline::CreateDeviceAndSwapChain(a, b, c, d, e, f, g, h, i, j, k, l);
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    return TRUE;
}
