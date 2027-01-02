#include "raytrace.h"

#include <dxgi1_4.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "rayshaders.h"

namespace offline {
namespace {
// Notes attached to the game's shaders.
const GUID kCode{0x6c1a2b0e, 0x3f57, 0x4d0b, {0x9a, 0x41, 0x52, 0x53, 0x55, 0x45, 0x36, 0x01}};      // a vertex shader's code
const GUID kWriter{0x6c1a2b0e, 0x3f57, 0x4d0b, {0x9a, 0x41, 0x52, 0x53, 0x55, 0x45, 0x36, 0x02}};    // the same shader, writing corners down

enum class Step { Store, Average, Memorize, Bounce, Mirror, Look };
struct Settings { UINT size[2], frame, reset, rays, moving, cells, unused, from, to, count, every, full[2]; };
constexpr UINT64 kSlot = 256, kSlots = 1024;                                                         // room for settings in every frame
constexpr UINT kMostInstances = 16384;

D3D12_RESOURCE_BARRIER Change(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER o{}; o.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; o.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b};
    return o;
}
D3D12_RESOURCE_BARRIER Finish(ID3D12Resource* r) { D3D12_RESOURCE_BARRIER o{}; o.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; o.UAV.pResource = r; return o; }
uint64_t Stir(uint64_t h, uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); return h * 0xff51afd7ed558ccdull; }

PFN_D3D12_CREATE_DEVICE Creator() {
    static const auto create = [] {
        const HMODULE module = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void*>(GetProcAddress(module, "D3D12CreateDevice"))) : nullptr;
    }();
    return create;
}
}

void RayTracer::Remember(ID3D11DeviceChild* shader, const void* code, SIZE_T size) {
    if (!shader || !code || size > 1u << 20) return;
    shader->SetPrivateData(kCode, static_cast<UINT>(size), code);
}

bool RayTracer::Supported(IDXGIAdapter* adapter, std::string& why) {
    const auto create = Creator();
    ComPtr<ID3D12Device5> device;
    if (!create || FAILED(create(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) { why = "no DirectX 12"; return false; }
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 rays{}; D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_5};
    if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &rays, sizeof rays)) || rays.RaytracingTier < D3D12_RAYTRACING_TIER_1_1 ||
        FAILED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof model)) || model.HighestShaderModel < D3D_SHADER_MODEL_6_5) {
        why = "the graphics card or its driver has no ray tracing"; return false;
    }
    return true;
}

bool RayTracer::Fail(const char* what, HRESULT code) {
    char text[128]; snprintf(text, sizeof text, "%s (0x%08lx)", what, static_cast<unsigned long>(code));
    error_ = text; ready_ = false;
    return false;
}

ComPtr<ID3D12Resource> RayTracer::Buffer(UINT64 size, D3D12_HEAP_TYPE heap, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
    const D3D12_HEAP_PROPERTIES where{heap};
    const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, size, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, flags};
    ComPtr<ID3D12Resource> made;
    if (const HRESULT hr = tracer_->CreateCommittedResource(&where, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&made)); FAILED(hr)) Fail("No memory for ray tracing", hr);
    return made;
}

// A picture both devices can use.
bool RayTracer::Make(Shared& image, UINT width, UINT height, DXGI_FORMAT format) {
    image = {};
    const CD3D11_TEXTURE2D_DESC desc(format, width, height, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, D3D11_USAGE_DEFAULT, 0, 1, 0,
                                     D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE);
    HRESULT hr = device_->CreateTexture2D(&desc, nullptr, &image.texture);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(image.texture.Get(), nullptr, &image.view);
    if (SUCCEEDED(hr)) hr = device_->CreateUnorderedAccessView(image.texture.Get(), nullptr, &image.write);
    ComPtr<IDXGIResource1> resource; HANDLE handle = nullptr;
    if (SUCCEEDED(hr)) hr = image.texture.As(&resource);
    if (SUCCEEDED(hr)) hr = resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle);
    if (SUCCEEDED(hr)) hr = tracer_->OpenSharedHandle(handle, IID_PPV_ARGS(&image.other));
    if (handle) CloseHandle(handle);
    return SUCCEEDED(hr) || Fail("A picture could not be shared", hr);
}

bool RayTracer::Start(ID3D11DeviceContext* context, bool rays, std::string& why) {
    Stop();
    context_ = context; tracing_ = rays;
    ComPtr<ID3D11Device> device; context->GetDevice(&device);
    ComPtr<IDXGIDevice> dxgi; ComPtr<IDXGIAdapter> adapter;
    HRESULT hr = device.As(&device_);
    if (SUCCEEDED(hr)) hr = context->QueryInterface(IID_PPV_ARGS(&context4_));
    if (SUCCEEDED(hr)) hr = device.As(&dxgi);
    if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(&adapter);
    if (FAILED(hr)) { why = "this Windows version is too old"; return Fail("No device", hr); }
    if (!rays) {
        if (!StartShapes(why)) return false;
        ready_ = true;
        return true;
    }
    if (!Supported(adapter.Get(), why)) return Fail(why.c_str());
    hr = Creator()(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&tracer_));
    const D3D12_COMMAND_QUEUE_DESC queue{D3D12_COMMAND_LIST_TYPE_DIRECT};
    if (SUCCEEDED(hr)) hr = tracer_->CreateCommandQueue(&queue, IID_PPV_ARGS(&queue_));
    for (auto& a : allocators_) if (SUCCEEDED(hr)) hr = tracer_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a));
    if (SUCCEEDED(hr)) hr = tracer_->CreateCommandList1(0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE, IID_PPV_ARGS(&commands_));
    if (SUCCEEDED(hr)) hr = device_->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&fence_));
    HANDLE handle = nullptr;
    if (SUCCEEDED(hr)) hr = fence_->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &handle);
    if (SUCCEEDED(hr)) hr = tracer_->OpenSharedHandle(handle, IID_PPV_ARGS(&fence12_));
    if (handle) CloseHandle(handle);
    if (FAILED(hr)) { why = "the second device could not be set up"; return Fail("No second device", hr); }
    value_ = 0; used_ = {};

    struct Code { const void* data; size_t size; };
    const Code codes[] = {{r_Store, sizeof r_Store}, {r_Average, sizeof r_Average}, {r_Memorize, sizeof r_Memorize}, {r_Bounce, sizeof r_Bounce}, {r_Mirror, sizeof r_Mirror}, {r_Look, sizeof r_Look}};
    hr = tracer_->CreateRootSignature(0, codes[0].data, codes[0].size, IID_PPV_ARGS(&layout_));
    for (size_t i = 0; i < steps_.size() && SUCCEEDED(hr); ++i) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{}; desc.pRootSignature = layout_.Get(); desc.CS = {codes[i].data, codes[i].size};
        hr = tracer_->CreateComputePipelineState(&desc, IID_PPV_ARGS(&steps_[i]));
    }
    const D3D12_DESCRIPTOR_HEAP_DESC views{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 12, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    if (SUCCEEDED(hr)) hr = tracer_->CreateDescriptorHeap(&views, IID_PPV_ARGS(&views_));
    if (FAILED(hr)) { why = "the ray tracing shaders could not be created"; return Fail("No shaders", hr); }

    constexpr auto write = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; constexpr auto common = D3D12_RESOURCE_STATE_COMMON;
    pool_ = Buffer(UINT64(kPoolCorners) * 16, D3D12_HEAP_TYPE_DEFAULT, write, common);
    if (pool_) cells_ = Buffer(UINT64(kCells) * 16, D3D12_HEAP_TYPE_DEFAULT, write, common);
    if (cells_) mean_ = Buffer(64, D3D12_HEAP_TYPE_DEFAULT, write, common);
    if (mean_) settings_ = Buffer(kFrames * kSlots * kSlot, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ);
    if (settings_) instances_ = Buffer(UINT64(kFrames) * kMostInstances * sizeof(D3D12_RAYTRACING_INSTANCE_DESC), D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ);
    if (instances_) votes_ = Buffer(kMostInstances * 8, D3D12_HEAP_TYPE_DEFAULT, write, common);
    if (votes_) noVotes_ = Buffer(kMostInstances * 8, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_NONE, common);     // new memory is always zero
    if (noVotes_) votesBack_ = Buffer(UINT64(kFrames) * kMostInstances * 8, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    if (votesBack_) times_ = Buffer(kFrames * 16, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    if (!times_) { why = "not enough graphics memory"; return false; }
    const D3D12_QUERY_HEAP_DESC clock{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, kFrames * 2};
    if (FAILED(tracer_->CreateQueryHeap(&clock, IID_PPV_ARGS(&clock_))) || FAILED(queue_->GetTimestampFrequency(&ticks_))) { why = "no clock"; return Fail("No clock"); }
    if (!StartShapes(why)) return false;
    if (!Make(corners_, kRow, kFreshCorners / kRow, DXGI_FORMAT_R32G32B32A32_FLOAT) || !Make(camera_, 10, 1, DXGI_FORMAT_R32G32B32A32_FLOAT)) { why = error_; return false; }
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ready_ = true;
    return true;
}

// Everything on the game's own device: what its vertex shaders write into, and what reads that.
bool RayTracer::StartShapes(std::string& why) {
    HRESULT hr = device_->CreateComputeShader(g_PlaceCorners, sizeof g_PlaceCorners, nullptr, &placeCorners_);
    if (SUCCEEDED(hr)) hr = device_->CreateComputeShader(g_PlaceChecks, sizeof g_PlaceChecks, nullptr, &placeChecks_);
    if (SUCCEEDED(hr)) hr = device_->CreateComputeShader(g_ShareCamera, sizeof g_ShareCamera, nullptr, &shareCamera_);
    if (SUCCEEDED(hr)) hr = device_->CreateVertexShader(g_MoveVs, sizeof g_MoveVs, nullptr, &moveVertex_);
    if (SUCCEEDED(hr)) hr = device_->CreatePixelShader(g_MovePs, sizeof g_MovePs, nullptr, &movePixel_);
    CD3D11_RASTERIZER_DESC sides{CD3D11_DEFAULT{}}; sides.CullMode = D3D11_CULL_NONE; sides.DepthClipEnable = FALSE;
    CD3D11_DEPTH_STENCIL_DESC depth{CD3D11_DEFAULT{}}; depth.DepthEnable = FALSE;
    if (SUCCEEDED(hr)) hr = device_->CreateRasterizerState(&sides, &bothSides_);
    if (SUCCEEDED(hr)) hr = device_->CreateDepthStencilState(&depth, &noDepth_);
    if (FAILED(hr)) { why = "the shaders for moving things could not be created"; return Fail("No shaders", hr); }

    const UINT room = tracing_ ? kFreshCorners : kMovingCorners;
    const CD3D11_BUFFER_DESC before(kMovingCorners * 16, D3D11_BIND_SHADER_RESOURCE);
    const CD3D11_BUFFER_DESC fresh(room * 16, D3D11_BIND_STREAM_OUTPUT | D3D11_BIND_SHADER_RESOURCE), checks(kCheckRows * 16, D3D11_BIND_STREAM_OUTPUT | D3D11_BIND_SHADER_RESOURCE),
        placed(kCheckRows * 16, D3D11_BIND_UNORDERED_ACCESS), range(16, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE), staging(kCheckRows * 16, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
    hr = device_->CreateBuffer(&fresh, nullptr, &fresh_);
    if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&before, nullptr, &before_);
    if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&checks, nullptr, &checksOnScreen_);
    if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&placed, nullptr, &checksPlaced_);
    if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&range, nullptr, &range_);
    for (auto& list : lists_) if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&staging, nullptr, &list.staging);
    const CD3D11_SHADER_RESOURCE_VIEW_DESC freshView(D3D11_SRV_DIMENSION_BUFFER, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, room), beforeView(D3D11_SRV_DIMENSION_BUFFER, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, kMovingCorners), checksView(D3D11_SRV_DIMENSION_BUFFER, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, kCheckRows);
    const CD3D11_UNORDERED_ACCESS_VIEW_DESC placedView(D3D11_UAV_DIMENSION_BUFFER, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, kCheckRows);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(fresh_.Get(), &freshView, &freshView_);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(before_.Get(), &beforeView, &beforeView_);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(checksOnScreen_.Get(), &checksView, &checksView_);
    if (SUCCEEDED(hr)) hr = device_->CreateUnorderedAccessView(checksPlaced_.Get(), &placedView, &checksWrite_);
    if (FAILED(hr)) { why = "not enough graphics memory"; return Fail("No room for the shapes", hr); }
    free_ = {{kMovingCorners, kPoolCorners - kMovingCorners}};
    list_ = &lists_[0]; error_.clear(); resetMemory_ = true;
    return true;
}

bool RayTracer::WaitFor(UINT64 value) {
    if (!fence12_) return true;
    if (fence12_->GetCompletedValue() >= value) return true;
    return SUCCEEDED(fence12_->SetEventOnCompletion(value, event_)) && WaitForSingleObject(event_, 8000) == WAIT_OBJECT_0;
}

void RayTracer::Stop() {
    if (queue_ && fence12_ && value_) WaitFor(value_);
    if (event_) CloseHandle(event_);
    event_ = nullptr; ready_ = tracing_ = false; context_ = nullptr; list_ = nullptr;
    meshes_.clear(); movers_.clear(); moversBefore_.clear(); moves_.clear(); builds_.clear(); free_.clear(); shapes_.clear(); spare_.clear(); movingShape_ = {};
    for (auto& l : lists_) l = {};
    for (auto* s : {&corners_, &camera_, &distance_, &normal_, &color_, &oldDistance_, &oldNormal_, &oldColor_, &light_, &mirror_, &polish_, &reach_}) *s = {};
    for (auto& s : steps_) s.Reset();
    for (auto& a : allocators_) a.Reset();
    pool_.Reset(); cells_.Reset(); mean_.Reset(); scratch_.Reset(); scene_.Reset(); settings_.Reset(); instances_.Reset(); votes_.Reset(); noVotes_.Reset(); votesBack_.Reset(); clock_.Reset(); times_.Reset(); milliseconds_ = 0;
    views_.Reset(); layout_.Reset(); commands_.Reset(); queue_.Reset(); fence12_.Reset(); tracer_.Reset();
    before_.Reset(); beforeView_.Reset(); moveVertex_.Reset(); movePixel_.Reset(); bothSides_.Reset(); noDepth_.Reset();
    fresh_.Reset(); checksOnScreen_.Reset(); checksPlaced_.Reset(); range_.Reset(); freshView_.Reset(); checksView_.Reset(); checksWrite_.Reset();
    placeCorners_.Reset(); placeChecks_.Reset(); shareCamera_.Reset(); fence_.Reset(); context4_.Reset(); device_.Reset();
    freshLow_ = 0; freshHigh_ = kFreshCorners; width_ = height_ = keptCount_ = movingCorners_ = skipped_ = strange_ = wrong_ = 0; numbers_.clear(); nextNumber_ = 1;
}

void RayTracer::Forget() {
    if (!ready_ || meshes_.empty()) return;
    WaitFor(value_);
    movers_.clear(); moversBefore_.clear(); meshes_.clear(); builds_.clear(); moves_.clear(); shapes_.clear(); spare_.clear();
    for (auto& l : lists_) { l.waiting = false; l.checks.clear(); }
    free_ = {{kMovingCorners, kPoolCorners - kMovingCorners}}; numbers_.clear(); nextNumber_ = 1;
    freshLow_ = 0; freshHigh_ = kFreshCorners; keptCount_ = strange_ = wrong_ = seen_ = unknown_ = 0; resetMemory_ = true; forgot_ = frame_;
}

void RayTracer::Skip() {
    if (!ready_ || (!freshLow_ && freshHigh_ == kFreshCorners && (!list_ || list_->checks.empty()))) return;      // used already
    moversBefore_.clear(); movers_.clear();
    if (list_) {
        for (const auto& c : list_->checks) if (c.at != kNone) if (const auto m = meshes_.find(c.mesh); m != meshes_.end()) Give(c.at, m->second.corners);
        list_->checks.clear();
    }
    freshLow_ = 0; freshHigh_ = kFreshCorners; moves_.clear(); newWriters_ = skipped_ = 0;
}

bool RayTracer::Resize(UINT width, UINT height) {
    if (width == width_ && height == height_) return true;
    WaitFor(value_);
    width_ = width; height_ = height; resetMemory_ = true;
    constexpr auto light = DXGI_FORMAT_R16G16B16A16_FLOAT, color = DXGI_FORMAT_R11G11B10_FLOAT, one = DXGI_FORMAT_R32_FLOAT;
    if (!Make(distance_, width, height, one) || !Make(oldDistance_, width, height, one) || !Make(normal_, width, height, light) || !Make(oldNormal_, width, height, light) ||
        !Make(color_, width, height, color) || !Make(oldColor_, width, height, color) || !Make(light_, width, height, light) || !Make(mirror_, width, height, light) ||
        !Make(polish_, width, height, light) || !Make(reach_, width, height, DXGI_FORMAT_R16_FLOAT)) return false;
    auto at = views_->GetCPUDescriptorHandleForHeapStart(); const UINT step = tracer_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for (const auto* s : {&camera_, &distance_, &normal_, &color_, &oldDistance_, &oldNormal_, &oldColor_, &corners_, &polish_}) { tracer_->CreateShaderResourceView(s->other.Get(), nullptr, at); at.ptr += step; }
    for (auto* r : {light_.other.Get(), mirror_.other.Get(), reach_.other.Get()}) { tracer_->CreateUnorderedAccessView(r, nullptr, nullptr, at); at.ptr += step; }
    return true;
}

// ---------------------------------------------------------------- collecting the shapes
UINT RayTracer::Take(UINT corners) {
    for (size_t i = 0; i < free_.size(); ++i) {
        if (free_[i].second < corners) continue;
        const UINT at = free_[i].first;
        free_[i].first += corners; free_[i].second -= corners;
        if (!free_[i].second) free_.erase(free_.begin() + static_cast<ptrdiff_t>(i));
        return at;
    }
    return kNone;
}
void RayTracer::Give(UINT at, UINT corners) {
    auto next = std::lower_bound(free_.begin(), free_.end(), std::pair<UINT, UINT>{at, 0});
    next = free_.insert(next, {at, corners});
    if (next + 1 != free_.end() && next->first + next->second == (next + 1)->first) { next->second += (next + 1)->second; free_.erase(next + 1); }
    if (next != free_.begin() && (next - 1)->first + (next - 1)->second == next->first) { (next - 1)->second += next->second; free_.erase(next); }
}

// Runs the game's draw again, but its corners go into a list instead of onto the screen.
void RayTracer::Capture(const Call& call, ID3D11GeometryShader* writer, UINT fresh, UINT check) {
    ComPtr<ID3D11PixelShader> pixels; context_->PSGetShader(&pixels, nullptr, nullptr);
    context_->PSSetShader(nullptr, nullptr, 0);
    context_->GSSetShader(writer, nullptr, 0);
    const auto run = [&](ID3D11Buffer* into, UINT at, UINT count, UINT instances) {
        context_->SOSetTargets(1, &into, &at);
        if (call.indexed) {
            if (call.instances) context_->DrawIndexedInstanced(count, instances, call.start, call.base, call.firstInstance); else context_->DrawIndexed(count, call.start, call.base);
        } else if (call.instances) context_->DrawInstanced(count, instances, call.start, call.firstInstance); else context_->Draw(count, call.start);
    };
    if (fresh != kNone) run(fresh_.Get(), fresh * 16, call.count, call.instances);
    if (check != kNone) run(checksOnScreen_.Get(), check * 48, 3, 1);
    ID3D11Buffer* none = nullptr; const UINT zero = 0;
    context_->SOSetTargets(1, &none, &zero);
    context_->GSSetShader(nullptr, nullptr, 0);
    context_->PSSetShader(pixels.Get(), nullptr, 0);
}

void RayTracer::Draw(const Call& call) {
    if (!ready_) return;
    const UINT64 total = UINT64(call.count) * std::max(call.instances, 1u);
    if (call.count < 3 || call.count % 3 || total > kFreshCorners) return;
    D3D11_PRIMITIVE_TOPOLOGY topology{}; context_->IAGetPrimitiveTopology(&topology);
    if (topology != D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST) return;
    // Only solid things: no glass, boost or glow, and nothing drawn without a distance.
    ComPtr<ID3D11BlendState> blend; float factor[4]; UINT mask = 0; context_->OMGetBlendState(&blend, factor, &mask);
    if (blend) { D3D11_BLEND_DESC d{}; blend->GetDesc(&d); if (d.RenderTarget[0].BlendEnable || !(d.RenderTarget[0].RenderTargetWriteMask & 7)) return; }
    ComPtr<ID3D11DepthStencilState> depth; UINT reference = 0; context_->OMGetDepthStencilState(&depth, &reference);
    if (depth) { D3D11_DEPTH_STENCIL_DESC d{}; depth->GetDesc(&d); if (!d.DepthEnable) return; }
    ComPtr<ID3D11VertexShader> vertex; ComPtr<ID3D11PixelShader> pixels; ComPtr<ID3D11GeometryShader> other; ComPtr<ID3D11HullShader> hull;
    context_->VSGetShader(&vertex, nullptr, nullptr); context_->PSGetShader(&pixels, nullptr, nullptr);
    context_->GSGetShader(&other, nullptr, nullptr); context_->HSGetShader(&hull, nullptr, nullptr);
    if (!vertex || !pixels || other || hull) return;

    ComPtr<ID3D11Buffer> corners, order; UINT stride = 0, offset = 0, orderOffset = 0; DXGI_FORMAT format{};
    context_->IAGetVertexBuffers(0, 1, &corners, &stride, &offset);
    if (call.indexed) context_->IAGetIndexBuffer(&order, &format, &orderOffset);
    uint64_t key = 1469598103934665603ull;
    for (const uint64_t v : {reinterpret_cast<uint64_t>(vertex.Get()), reinterpret_cast<uint64_t>(corners.Get()), reinterpret_cast<uint64_t>(order.Get()), uint64_t(offset) << 32 | orderOffset,
                             uint64_t(call.count) << 32 | call.start, uint64_t(static_cast<UINT>(call.base)) << 32 | call.instances, uint64_t(call.firstInstance)}) key = Stir(key, v);
    Mesh& mesh = meshes_[key]; ++seen_;
    if (!mesh.corners) {
        ++unknown_;
        mesh.corners = static_cast<UINT>(total); mesh.id = nextId_++;
        ComPtr<ID3D11RasterizerState> sides; context_->RSGetState(&sides);
        D3D11_RASTERIZER_DESC d{D3D11_FILL_SOLID, D3D11_CULL_BACK}; if (sides) sides->GetDesc(&d);
        mesh.sides = d.CullMode == D3D11_CULL_NONE ? 0 : (d.CullMode == D3D11_CULL_BACK) != (d.FrontCounterClockwise != FALSE) ? 1 : 2;     // which side can be seen: both, clockwise, the other
        mesh.tooBig = mesh.corners > 900000;
    }
    if (mesh.last != frame_) { mesh.copies = 0; mesh.pictures = frame_ <= mesh.last + 3 ? mesh.pictures + 1 : 1; }
    mesh.last = frame_;
    if (mesh.tooBig) { ++skipped_; return; }

    // Smoke, sparks and the like are drawn from a new place in memory every time. Real things are there for longer than that.
    if (mesh.pictures < 4 && mesh.kept.empty()) return;
    // Known things are only looked at now and then; new and moving ones always.
    const bool look = list_ && ((mesh.wanted && !mesh.moving) || (mesh.id + frame_) % 4 == 0) && list_->checks.size() < kChecks;
    const bool take = mesh.moving || (look && mesh.wanted && !mesh.waiting);
    if (!take && !look) return;
    ComPtr<ID3D11GeometryShader> writer; UINT size = sizeof(void*);
    {
        IUnknown* have = nullptr;
        if (SUCCEEDED(vertex->GetPrivateData(kWriter, &size, &have)) && have) { have->QueryInterface(IID_PPV_ARGS(&writer)); have->Release(); }
    }
    if (!writer) {
        size = 0;
        if (newWriters_ >= 6 || FAILED(vertex->GetPrivateData(kCode, &size, nullptr)) || !size) return;
        std::vector<BYTE> code(size);
        if (FAILED(vertex->GetPrivateData(kCode, &size, code.data()))) return;
        const D3D11_SO_DECLARATION_ENTRY entry{0, "SV_Position", 0, 0, 4, 0}; const UINT row = 16;
        ++newWriters_;
        if (FAILED(device_->CreateGeometryShaderWithStreamOutput(code.data(), code.size(), &entry, 1, &row, 1, D3D11_SO_NO_RASTERIZED_STREAM, nullptr, &writer))) {
            vertex->SetPrivateData(kCode, 0, nullptr);                   // never again for this one
            return;
        }
        vertex->SetPrivateDataInterface(kWriter, writer.Get());
    }
    UINT fresh = kNone, keep = kNone;
    if (take && mesh.moving && freshLow_ + mesh.corners <= std::min(kMovingCorners, freshHigh_)) { fresh = freshLow_; freshLow_ += mesh.corners; }
    if (fresh != kNone) movers_.push_back({Stir(key, ++mesh.copies), fresh, mesh.corners});
    // New things come in over several frames, so the game doesn't stop for them.
    if (take && !mesh.moving && !tracing_) keep = Take(mesh.corners);        // only its place is of interest
    if (take && !mesh.moving && tracing_ && freshHigh_ - freshLow_ >= mesh.corners && (freshHigh_ == kFreshCorners || kFreshCorners - freshHigh_ + mesh.corners <= 600000) && moves_.size() < 200) {
        keep = Take(mesh.corners);
        if (keep != kNone) { freshHigh_ -= mesh.corners; fresh = freshHigh_; moves_.push_back({fresh, keep, mesh.corners}); }
    }
    UINT check = kNone;
    if (look) { check = static_cast<UINT>(list_->checks.size()); list_->checks.push_back({key, keep}); }
    if (fresh != kNone || check != kNone) Capture(call, writer.Get(), fresh, check);
}

// Where were the things that were looked at? The answer comes a few frames later, so the game never waits.
void RayTracer::ReadChecks() {
    for (auto& list : lists_) {
        if (!list.waiting) continue;
        D3D11_MAPPED_SUBRESOURCE map{};
        const HRESULT hr = context_->Map(list.staging.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING) continue;
        list.waiting = false;
        if (SUCCEEDED(hr)) {
            struct Place { const Check* check; float corner[9]; };
            std::unordered_map<uint64_t, std::vector<Place>> groups;
            const auto* data = static_cast<const float*>(map.pData);
            for (size_t i = 0; i < list.checks.size(); ++i, data += 12) {
                Place p{&list.checks[i], {data[0], data[1], data[2], data[4], data[5], data[6], data[8], data[9], data[10]}};
                groups[p.check->mesh].push_back(p);
            }
            float camera[16]; std::copy(data, data + 16, camera);
            context_->Unmap(list.staging.Get(), 0);
            const bool all = list.checks.size() < kChecks;               // otherwise some things weren't looked at
            const auto inView = [&](const float* corner) {
                for (int n = 0; n < 3; ++n, corner += 3) {
                    const float x = corner[0] - camera[12], y = corner[1] - camera[13], z = corner[2] - camera[14];
                    const auto along = [&](int row) { return camera[row] * x + camera[row + 1] * y + camera[row + 2] * z; };
                    const float ahead = along(8);
                    if (ahead > 10.0f && std::abs(along(0) + camera[3] * ahead) < 0.96f * ahead && std::abs(along(4) + camera[7] * ahead) < 0.96f * ahead) return true;
                }
                return false;
            };
            UINT known = 0, unknown = 0;
            for (auto& [key, places] : groups) {
                const auto found = meshes_.find(key);
                if (found == meshes_.end()) continue;
                Mesh& mesh = found->second;
                bool news = false; float nearest = 1e9f;
                for (auto& k : mesh.kept) k.seen = false;
                std::vector<const Place*> fresh;
                const auto same = [](const float* a, const float* b) { for (int i = 0; i < 9; ++i) if (!(std::abs(a[i] - b[i]) < 1.0f)) return false; return true; };
                for (const auto& p : places) {
                    bool match = false;
                    for (auto& k : mesh.kept) if (same(k.corner, p.corner)) { k.seen = match = true; ++k.steady; break; }
                    if (match) { ++known; if (p.check->at != kNone) Give(p.check->at, mesh.corners); } else fresh.push_back(&p);
                }
                for (const Place* p : fresh) {
                    ++unknown; news = true;
                    for (size_t i = 0; i < mesh.kept.size();) {
                        const auto& k = mesh.kept[i]; float d = 0;
                        for (int n = 0; n < 3; ++n) d += (k.corner[n] - p->corner[n]) * (k.corner[n] - p->corner[n]);
                        // A pitch is made of many equal pieces. One leaves the picture while the next one comes in beside it, and that
                        // isn't driving. So only a place counts that the camera still sees, and where it was for a moment only.
                        if (!k.seen && all && k.steady < 4 && inView(k.corner)) nearest = std::min(nearest, std::sqrt(d));
                        // This copy of a moving thing drove off, others of the same kind can stay.
                        if (!k.seen && mesh.moving && d < 700.0f * 700.0f) Drop(mesh, i); else ++i;
                    }
                    if (p->check->at == kNone) continue;
                    bool twice = mesh.moving; for (const auto& k : mesh.kept) twice |= same(k.corner, p->corner);
                    const bool real = std::all_of(p->corner, p->corner + 9, [](float v) { return std::isfinite(v) && std::abs(v) < 2e5f; });
                    if (twice || !real || keptCount_ + 1 >= kMostInstances) { Give(p->check->at, mesh.corners); continue; }
                    Kept k{}; std::copy(p->corner, p->corner + 9, k.corner); k.at = p->check->at; k.seen = true; k.since = frame_; k.group = Group::Unknown;
                    if (numbers_.empty()) k.number = nextNumber_++; else { k.number = numbers_.back(); numbers_.pop_back(); }
                    mesh.kept.push_back(k); builds_.push_back({key, k.at}); ++keptCount_;
                }
                mesh.waiting = 0;
                mesh.wanted = news && !mesh.moving;
                if (mesh.moving) {
                    // Was that right? What never really drives anywhere goes back to the things that stand still.
                    bool left = false, came = false; std::vector<std::array<float, 9>> spots;
                    for (const auto& p : places) {
                        came |= std::none_of(mesh.spots.begin(), mesh.spots.end(), [&](const auto& s) { return same(s.data(), p.corner); });
                        std::copy(p.corner, p.corner + 9, spots.emplace_back().begin());
                    }
                    if (came) for (const auto& s : mesh.spots) left |= inView(s.data()) && std::none_of(places.begin(), places.end(), [&](const Place& p) { return same(s.data(), p.corner); });
                    if (left && all) { ++mesh.drove; mesh.still = 0; } else ++mesh.still;
                    mesh.spots = std::move(spots);
                    if (mesh.drove < 12 && mesh.still > 90) { mesh.moving = false; mesh.wanted = true; mesh.moves = 0; mesh.spots.clear(); continue; }
                }
                // It is gone from where it was and turns up close by: this one moves.
                if (news && nearest < 700.0f) mesh.moves += 2; else if (mesh.moves) --mesh.moves;
                if (mesh.moves >= 8 && !mesh.moving) {
                    mesh.moving = true; mesh.drove = mesh.still = 0;
                    for (size_t i = mesh.kept.size(); i-- > 0;) if (mesh.kept[i].steady < 4 || !mesh.kept[i].seen) Drop(mesh, i);
                }
            }
            // Nearly nothing is where it was: another arena was loaded.
            if (known + unknown >= 30) strange_ = known * 4 < unknown && keptCount_ > 60 ? strange_ + 1 : 0;
        }
        list.checks.clear();
    }
    if (strange_ > 12) Forget();
}

void RayTracer::Drop(Mesh& mesh, size_t at) {
    if (mesh.kept[at].shape) spare_.insert({mesh.kept[at].room, {mesh.kept[at].shape, frame_}});
    Give(mesh.kept[at].at, mesh.corners); numbers_.push_back(mesh.kept[at].number); --keptCount_;
    mesh.kept.erase(mesh.kept.begin() + static_cast<ptrdiff_t>(at));
}

// Sorts the shapes by what the picture said about them a few frames ago. Only shapes the picture showed give light and shadow.
void RayTracer::Judge(const UINT* votes) {
    float trusted = 0, denied = 0;
    for (auto it = meshes_.begin(); it != meshes_.end();) {
        Mesh& mesh = it->second;
        // Nothing of it is left and nobody draws it any more.
        if (mesh.kept.empty() && frame_ > mesh.last + (mesh.pictures < 4 ? 30 : 300)) { it = meshes_.erase(it); continue; }
        ++it;
        for (size_t i = 0; i < mesh.kept.size();) {
            Kept& k = mesh.kept[i++];
            // The picture never showed it, or it was there only once, and now it isn't drawn any more.
            if ((k.group == Group::Unknown || k.steady < 2) && !mesh.moving && frame_ > std::max(mesh.last, k.since) + 240) { Drop(mesh, --i); continue; }
            // Drawn in one place once and never again: smoke, sparks and other things that come and go.
            if (k.group == Group::Unknown && !k.seen && frame_ > k.since + (k.steady ? 1200 : 240)) { Drop(mesh, --i); continue; }
            const float good = static_cast<float>(votes[k.number * 2]), bad = static_cast<float>(votes[k.number * 2 + 1]);
            if (good + bad == 0.0f || frame_ < k.since + kFrames + 2) continue;
            if (k.group != Group::Unknown) { trusted += good; denied += bad; }
            k.good = k.good * 0.97f + good; k.bad = k.bad * 0.97f + bad;
            const float share = k.good / (k.good + k.bad);
            if (k.good + k.bad < 4.0f) continue;
            k.group = share > 0.65f ? Group::Solid : share > 0.12f ? Group::Thin : Group::Unknown;
            // Nobody drew it for a while and the picture says it's gone.
            if (share < 0.05f && k.bad > 20.0f && frame_ > mesh.last + 60) Drop(mesh, --i);
        }
    }
    // Much of what was there before is gone all at once: another arena was loaded.
    wrong_ = trusted + denied > 500.0f && denied > 0.3f * (trusted + denied) ? wrong_ + 1 : 0;
}

// ---------------------------------------------------------------- tracing
D3D12_GPU_VIRTUAL_ADDRESS RayTracer::Shape(ID3D12GraphicsCommandList4* list, UINT at, UINT corners, Block* fixed, UINT64& scratchUsed, UINT64* room) {
    D3D12_RAYTRACING_GEOMETRY_DESC geometry{}; geometry.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
    geometry.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    geometry.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT; geometry.Triangles.VertexCount = corners;
    geometry.Triangles.VertexBuffer = {pool_->GetGPUVirtualAddress() + UINT64(at) * 16, 16};
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
    build.Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL; build.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    build.Inputs.Flags = fixed ? D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD : D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    build.Inputs.NumDescs = 1; build.Inputs.pGeometryDescs = &geometry;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO need{}; tracer_->GetRaytracingAccelerationStructurePrebuildInfo(&build.Inputs, &need);
    const UINT64 size = (need.ResultDataMaxSizeInBytes + 255) & ~255ull, work = (need.ScratchDataSizeInBytes + 255) & ~255ull;
    if (!scratch_ || scratchUsed + work > scratch_->GetDesc().Width) return 0;
    Block* block = fixed; D3D12_GPU_VIRTUAL_ADDRESS again = 0;
    if (!fixed) for (auto i = spare_.lower_bound(size); i != spare_.end() && i->first <= size * 2; ++i) {
        if (frame_ <= i->second.since + kFrames + 1) continue;           // the graphics card may still read it
        again = i->second.at; *room = i->first; spare_.erase(i); break;
    }
    if (again) {}
    else if (fixed) { fixed->used = 0; if (fixed->size < size) return 0; }
    else {
        if (shapes_.empty() || shapes_.back().used + size > shapes_.back().size) {
            Block made; made.size = std::max<UINT64>(size, 64ull << 20);
            made.buffer = Buffer(made.size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
            if (!made.buffer) return 0;
            shapes_.push_back(std::move(made));
        }
        block = &shapes_.back(); *room = size;
    }
    build.DestAccelerationStructureData = again ? again : block->buffer->GetGPUVirtualAddress() + block->used;
    build.ScratchAccelerationStructureData = scratch_->GetGPUVirtualAddress() + scratchUsed;
    if (!again) block->used += size;
    scratchUsed += work;
    list->BuildRaytracingAccelerationStructure(&build, 0, nullptr);
    return build.DestAccelerationStructureData;
}

// On the game's device: corners back into the arena, and everything the rays need to know.
void RayTracer::Place(ID3D11ShaderResourceView* cameras) {
    const auto place = [&](ID3D11ComputeShader* shader, ID3D11ShaderResourceView* from, ID3D11UnorderedAccessView* to, UINT first, UINT count, UINT more = 0) {
        D3D11_MAPPED_SUBRESOURCE map{}; const UINT range[4] = {first, count, 0, 0};
        if (FAILED(context_->Map(range_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return;
        std::memcpy(map.pData, range, sizeof range); context_->Unmap(range_.Get(), 0);
        ID3D11ShaderResourceView* in[2] = {cameras, from}; ID3D11Buffer* settings = range_.Get();
        context_->CSSetConstantBuffers(0, 1, &settings); context_->CSSetUnorderedAccessViews(0, 1, &to, nullptr); context_->CSSetShaderResources(0, 2, in);
        context_->CSSetShader(shader, nullptr, 0); context_->Dispatch((count + more + 63) / 64, 1, 1);
        ID3D11UnorderedAccessView* none = nullptr; context_->CSSetUnorderedAccessViews(0, 1, &none, nullptr);
    };
    ComPtr<ID3D11Buffer> settingsBefore; context_->CSGetConstantBuffers(0, 1, &settingsBefore);
    if (tracing_) place(shareCamera_.Get(), nullptr, camera_.write.Get(), 0, 1);
    if (tracing_ && freshLow_) place(placeCorners_.Get(), freshView_.Get(), corners_.write.Get(), 0, freshLow_);
    if (tracing_ && freshHigh_ < kFreshCorners) place(placeCorners_.Get(), freshView_.Get(), corners_.write.Get(), freshHigh_, kFreshCorners - freshHigh_);
    if (list_ && !list_->checks.empty()) {
        place(placeChecks_.Get(), checksView_.Get(), checksWrite_.Get(), 0, static_cast<UINT>(list_->checks.size()) * 3, 4);
        context_->CopyResource(list_->staging.Get(), checksPlaced_.Get());
        list_->waiting = true;
        for (const auto& c : list_->checks) if (c.at != kNone) if (const auto m = meshes_.find(c.mesh); m != meshes_.end()) m->second.waiting = 1;
    }
    ID3D11Buffer* back = settingsBefore.Get(); context_->CSSetConstantBuffers(0, 1, &back);
}

bool RayTracer::Trace(ID3D11ShaderResourceView* cameras, const Images& images, UINT width, UINT height, UINT every, UINT fullWidth, UINT fullHeight, UINT rays, bool mirrored, bool reset) {
    if (!Rays() || !Resize(width, height)) return false;
    if (wrong_ > 5) Forget();
    const size_t now = frame_ % kFrames;
    if (!WaitFor(used_[now])) return Fail("The graphics card stopped answering", tracer_->GetDeviceRemovedReason());

    if (used_[now]) {
        UINT64* t = nullptr; const D3D12_RANGE read{now * 16, now * 16 + 16}, none{};
        if (SUCCEEDED(times_->Map(0, &read, reinterpret_cast<void**>(&t)))) {
            const float took = static_cast<float>(1000.0 * static_cast<double>(t[now * 2 + 1] - t[now * 2]) / static_cast<double>(ticks_));
            if (took > 0.0f && took < 1000.0f) milliseconds_ = milliseconds_ > 0.0f ? milliseconds_ * 0.95f + took * 0.05f : took;
            times_->Unmap(0, &none);
        }
        UINT* votes = nullptr; const UINT64 from = UINT64(now) * kMostInstances * 8; const D3D12_RANGE part{from, from + nextNumber_ * 8ull};
        if (SUCCEEDED(votesBack_->Map(0, &part, reinterpret_cast<void**>(&votes)))) { Judge(votes + from / 4); votesBack_->Unmap(0, &none); }
    }

    Place(cameras);
    context_->CopyResource(oldDistance_.texture.Get(), distance_.texture.Get()); context_->CopyResource(oldNormal_.texture.Get(), normal_.texture.Get());
    context_->CopyResource(oldColor_.texture.Get(), images.remembered);
    context_->CopyResource(distance_.texture.Get(), images.distance); context_->CopyResource(normal_.texture.Get(), images.normal); context_->CopyResource(color_.texture.Get(), images.color);
    context_->CopyResource(polish_.texture.Get(), images.polish);
    context4_->Signal(fence_.Get(), ++value_); context_->Flush();

    // On the device that traces.
    allocators_[now]->Reset(); commands_->Reset(allocators_[now].Get(), nullptr);
    auto* list = commands_.Get();
    list->EndQuery(clock_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(now) * 2);
    UINT64 slot = now * kSlots; BYTE* settings = nullptr; D3D12_RAYTRACING_INSTANCE_DESC* instances = nullptr; const D3D12_RANGE none{};
    if (FAILED(settings_->Map(0, &none, reinterpret_cast<void**>(&settings))) || FAILED(instances_->Map(0, &none, reinterpret_cast<void**>(&instances)))) return Fail("No settings");
    instances += now * kMostInstances;
    const bool clean = reset || resetMemory_; resetMemory_ = false;
    Settings s{{width, height}, static_cast<UINT>(frame_), clean, rays, 0, kCells, 0, 0, 0, 0, every, {fullWidth, fullHeight}};
    const auto run = [&](Step step, UINT x, UINT y) {
        std::memcpy(settings + slot * kSlot, &s, sizeof s);
        list->SetPipelineState(steps_[static_cast<size_t>(step)].Get());
        list->SetComputeRootConstantBufferView(0, settings_->GetGPUVirtualAddress() + slot * kSlot); ++slot;
        list->Dispatch(x, y, 1);
    };
    ID3D12DescriptorHeap* heaps[] = {views_.Get()}; list->SetDescriptorHeaps(1, heaps);
    list->SetComputeRootSignature(layout_.Get()); list->SetComputeRootDescriptorTable(6, views_->GetGPUDescriptorHandleForHeapStart());
    constexpr auto common = D3D12_RESOURCE_STATE_COMMON, write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS, read = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    auto barrier = Change(pool_.Get(), common, write); list->ResourceBarrier(1, &barrier);
    list->SetComputeRootUnorderedAccessView(3, pool_->GetGPUVirtualAddress());
    if (freshLow_) { s.from = s.to = 0; s.count = freshLow_; run(Step::Store, (s.count + 63) / 64, 1); }
    for (const auto& m : moves_) { s.from = m.from; s.to = m.to; s.count = m.count; run(Step::Store, (s.count + 63) / 64, 1); }
    barrier = Change(pool_.Get(), write, read); list->ResourceBarrier(1, &barrier);

    if (!scratch_) scratch_ = Buffer(128ull << 20, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, common);
    if (!movingShape_.buffer) { movingShape_.size = 192ull << 20; movingShape_.buffer = Buffer(movingShape_.size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE); }
    if (!scratch_ || !movingShape_.buffer) { commands_->Close(); return false; }
    UINT64 work = 0;
    const auto moving = freshLow_ ? Shape(list, 0, freshLow_, &movingShape_, work) : 0;
    size_t built = 0;
    for (UINT corners = 0; built < builds_.size() && built < 96 && corners < 900000; ++built) {
        const auto m = meshes_.find(builds_[built].mesh);
        if (m == meshes_.end()) continue;
        for (auto& k : m->second.kept) if (k.at == builds_[built].at && !k.shape) {
            k.shape = Shape(list, k.at, m->second.corners, nullptr, work, &k.room); corners += m->second.corners;
            break;
        }
        if (!error_.empty()) { commands_->Close(); return false; }
    }
    builds_.erase(builds_.begin(), builds_.begin() + static_cast<ptrdiff_t>(built));
    barrier = Finish(nullptr); list->ResourceBarrier(1, &barrier);

    UINT count = 0;
    const auto add = [&](D3D12_GPU_VIRTUAL_ADDRESS shape, UINT at, UINT number, Group group, UINT sides) {
        auto& i = instances[count++]; i = {};
        i.Transform[0][0] = i.Transform[1][1] = i.Transform[2][2] = 1.0f;
        i.InstanceID = at / 3; i.InstanceMask = static_cast<UINT>(group); i.AccelerationStructure = shape;
        i.InstanceContributionToHitGroupIndex = number;
        i.Flags = !sides ? D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE : (sides == 2) != mirrored ? D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_FRONT_COUNTERCLOCKWISE : D3D12_RAYTRACING_INSTANCE_FLAG_NONE;
    };
    // Places in the pool start at a multiple of 3, so a place is also a number of triangles. What moves comes first and is told apart by its number.
    if (moving) add(moving, 0, 0, Group::Moving, 0);
    for (const auto& [key, mesh] : meshes_) for (const auto& k : mesh.kept) if (k.shape && count < kMostInstances) add(k.shape, k.at, k.number, k.group, mesh.sides);
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC scene{};
    scene.Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL; scene.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    scene.Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    scene.Inputs.NumDescs = kMostInstances;
    if (!scene_) {
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO need{}; tracer_->GetRaytracingAccelerationStructurePrebuildInfo(&scene.Inputs, &need);
        scene_ = Buffer(need.ResultDataMaxSizeInBytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        if (!scene_) { commands_->Close(); return false; }
    }
    scene.Inputs.NumDescs = count; scene.Inputs.InstanceDescs = instances_->GetGPUVirtualAddress() + now * kMostInstances * sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO need{}; tracer_->GetRaytracingAccelerationStructurePrebuildInfo(&scene.Inputs, &need);
    if (work + need.ScratchDataSizeInBytes > scratch_->GetDesc().Width) { commands_->Close(); return Fail("The arena is too big for ray tracing"); }
    scene.DestAccelerationStructureData = scene_->GetGPUVirtualAddress(); scene.ScratchAccelerationStructureData = scratch_->GetGPUVirtualAddress() + work;
    list->BuildRaytracingAccelerationStructure(&scene, 0, nullptr);
    list->ResourceBarrier(1, &barrier);

    s.moving = freshLow_ / 3; s.from = s.to = s.count = 0;
    list->SetComputeRootShaderResourceView(1, scene_->GetGPUVirtualAddress()); list->SetComputeRootShaderResourceView(2, pool_->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(3, cells_->GetGPUVirtualAddress()); list->SetComputeRootUnorderedAccessView(4, mean_->GetGPUVirtualAddress());
    barrier = Change(votes_.Get(), common, D3D12_RESOURCE_STATE_COPY_DEST); list->ResourceBarrier(1, &barrier);
    list->CopyBufferRegion(votes_.Get(), 0, noVotes_.Get(), 0, kMostInstances * 8);
    barrier = Change(votes_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, write); list->ResourceBarrier(1, &barrier);
    list->SetComputeRootUnorderedAccessView(5, votes_->GetGPUVirtualAddress());
    const UINT block = height > 1000 ? 8 : 4;
    run(Step::Look, (width / block + 7) / 8, (height / block + 7) / 8);
    barrier = Change(votes_.Get(), write, D3D12_RESOURCE_STATE_COPY_SOURCE); list->ResourceBarrier(1, &barrier);
    list->CopyBufferRegion(votesBack_.Get(), UINT64(now) * kMostInstances * 8, votes_.Get(), 0, kMostInstances * 8);
    barrier = Change(votes_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, common); list->ResourceBarrier(1, &barrier);
    barrier = Finish(nullptr);
    run(Step::Average, 1, 1);
    if (!clean) run(Step::Memorize, (width / 3 + 7) / 8, (height / 3 + 7) / 8);
    list->ResourceBarrier(1, &barrier);
    run(Step::Bounce, (width + 7) / 8, (height + 7) / 8);
    run(Step::Mirror, (width + 7) / 8, (height + 7) / 8);
    list->ResourceBarrier(1, &barrier);
    barrier = Change(pool_.Get(), read, common); list->ResourceBarrier(1, &barrier);
    list->EndQuery(clock_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(now) * 2 + 1);
    list->ResolveQueryData(clock_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(now) * 2, 2, times_.Get(), now * 16);
    settings_->Unmap(0, nullptr); instances_->Unmap(0, nullptr);
    if (const HRESULT hr = list->Close(); FAILED(hr)) return Fail("The rays could not be prepared", hr);
    queue_->Wait(fence12_.Get(), value_);
    ID3D12CommandList* lists[] = {list}; queue_->ExecuteCommandLists(1, lists);
    queue_->Signal(fence12_.Get(), ++value_); used_[now] = value_;
    context4_->Wait(fence_.Get(), value_);
    if (const HRESULT hr = tracer_->GetDeviceRemovedReason(); FAILED(hr)) return Fail("The graphics card stopped ray tracing", hr);

    EndPicture();
    return true;
}

void RayTracer::FinishPicture(ID3D11ShaderResourceView* cameras) {
    if (!ready_ || tracing_) return;
    Place(cameras); builds_.clear();
    EndPicture();
}

void RayTracer::EndPicture() {
    if (freshLow_) { const D3D11_BOX part{0, 0, 0, freshLow_ * 16, 1, 1}; context_->CopySubresourceRegion(before_.Get(), 0, 0, 0, 0, fresh_.Get(), 0, &part); }
    moversBefore_.clear();
    for (const auto& m : movers_) moversBefore_[m.mesh] = m.at;
    movers_.clear();
    movingCorners_ = freshLow_;
    freshLow_ = 0; freshHigh_ = kFreshCorners; moves_.clear(); newWriters_ = skipped_ = 0;
    ReadChecks();
    list_ = nullptr;
    for (auto& l : lists_) if (!l.waiting) { l.checks.clear(); list_ = &l; break; }
    ++frame_;
    // Nearly everything in this picture is new: another arena was loaded, and the old one must not throw shadows.
    if (seen_ > 40 && unknown_ * 5 > seen_ * 4 && meshes_.size() > unknown_ + 40 && frame_ > forgot_ + 30) Forget();
    seen_ = unknown_ = 0;
}

void RayTracer::DrawMoves(ID3D11RenderTargetView* to, ID3D11ShaderResourceView* distance, const D3D11_VIEWPORT& view) {
    constexpr float nothing[4]{};
    context_->ClearRenderTargetView(to, nothing);
    if (!ready_ || movers_.empty() || moversBefore_.empty()) return;
    // Everything the game set up comes back afterwards.
    ComPtr<ID3D11InputLayout> input; D3D11_PRIMITIVE_TOPOLOGY topology{}; ComPtr<ID3D11VertexShader> vertex; ComPtr<ID3D11PixelShader> pixel; ComPtr<ID3D11GeometryShader> geometry; ComPtr<ID3D11HullShader> hull;
    ComPtr<ID3D11Buffer> constants; ID3D11ShaderResourceView *vertexViews[2]{}, *pixelView = nullptr; ComPtr<ID3D11RasterizerState> raster; ComPtr<ID3D11DepthStencilState> depth; ComPtr<ID3D11BlendState> blend;
    ID3D11RenderTargetView* targets[8]{}; ComPtr<ID3D11DepthStencilView> target; D3D11_VIEWPORT views[16]{}; UINT viewCount = 16, reference = 0, mask = 0; float factor[4]{};
    context_->IAGetInputLayout(&input); context_->IAGetPrimitiveTopology(&topology); context_->VSGetShader(&vertex, nullptr, nullptr); context_->PSGetShader(&pixel, nullptr, nullptr);
    context_->GSGetShader(&geometry, nullptr, nullptr); context_->HSGetShader(&hull, nullptr, nullptr); context_->VSGetConstantBuffers(0, 1, &constants);
    context_->VSGetShaderResources(1, 2, vertexViews); context_->PSGetShaderResources(3, 1, &pixelView); context_->RSGetState(&raster); context_->RSGetViewports(&viewCount, views);
    context_->OMGetDepthStencilState(&depth, &reference); context_->OMGetBlendState(&blend, factor, &mask); context_->OMGetRenderTargets(8, targets, &target);

    ID3D11ShaderResourceView* in[2] = {freshView_.Get(), beforeView_.Get()}; ID3D11Buffer* range = range_.Get();
    context_->OMSetRenderTargets(1, &to, nullptr); context_->OMSetBlendState(nullptr, nullptr, ~0u); context_->OMSetDepthStencilState(noDepth_.Get(), 0);
    context_->RSSetState(bothSides_.Get()); context_->RSSetViewports(1, &view);
    context_->IASetInputLayout(nullptr); context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->HSSetShader(nullptr, nullptr, 0); context_->GSSetShader(nullptr, nullptr, 0);
    context_->VSSetShader(moveVertex_.Get(), nullptr, 0); context_->VSSetShaderResources(1, 2, in); context_->VSSetConstantBuffers(0, 1, &range);
    context_->PSSetShader(movePixel_.Get(), nullptr, 0); context_->PSSetShaderResources(3, 1, &distance);
    for (const auto& m : movers_) {
        const auto was = moversBefore_.find(m.mesh);
        D3D11_MAPPED_SUBRESOURCE map{};
        if (was == moversBefore_.end() || FAILED(context_->Map(range_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) continue;
        const UINT values[4] = {m.at, m.count, was->second, 0}; std::memcpy(map.pData, values, sizeof values); context_->Unmap(range_.Get(), 0);
        context_->Draw(m.count, 0);
    }

    context_->OMSetRenderTargets(8, targets, target.Get()); context_->OMSetBlendState(blend.Get(), factor, mask); context_->OMSetDepthStencilState(depth.Get(), reference);
    context_->RSSetState(raster.Get()); context_->RSSetViewports(viewCount, views); context_->IASetInputLayout(input.Get()); context_->IASetPrimitiveTopology(topology);
    context_->HSSetShader(hull.Get(), nullptr, 0); context_->GSSetShader(geometry.Get(), nullptr, 0); context_->VSSetShader(vertex.Get(), nullptr, 0); context_->PSSetShader(pixel.Get(), nullptr, 0);
    context_->VSSetShaderResources(1, 2, vertexViews); context_->PSSetShaderResources(3, 1, &pixelView); ID3D11Buffer* back = constants.Get(); context_->VSSetConstantBuffers(0, 1, &back);
    for (auto* v : vertexViews) if (v) v->Release();
    if (pixelView) pixelView->Release();
    for (auto* t : targets) if (t) t->Release();
}

std::string RayTracer::Report() const {
    UINT64 used = 0; size_t moving = 0, solid = 0, thin = 0, big = 0;
    for (const auto& [key, m] : meshes_) { used += m.kept.size() * UINT64(m.corners); moving += m.moving; big += m.tooBig; for (const auto& k : m.kept) { solid += k.group == Group::Solid; thin += k.group == Group::Thin; } }
    char text[300]; snprintf(text, sizeof text, "%.2f ms, %zu shapes known, %u kept with %llu triangles, %zu moving with %u triangles, %zu proven, %zu thin, %zu too big, %zu waiting", milliseconds_, meshes_.size(), keptCount_,
                             static_cast<unsigned long long>(used / 3), moving, movingCorners_ / 3, solid, thin, big, builds_.size());
    return text;
}
}
