#include "effects.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "shaders.h"

namespace offline {
namespace {
enum Shader { PrepareCamera, Distance, DistanceMsaa, Match, Shrink, Normals, Surface, Polish, Bounce, Merge, Reflect, Settle, SettleMirror, Blur, BlurMirror, GlowDown, GlowUp,
              Mood, Beams, Compose, Remember, Upscale, Motion, Finish, Count };
struct Code { const BYTE* data; size_t size; };
const Code codes[Count] = {
#define CODE(name) {g_##name, sizeof g_##name}
    CODE(PrepareCamera), CODE(Distance), CODE(DistanceMsaa), CODE(Match), CODE(Shrink), CODE(Normals), CODE(Surface), CODE(Polish), CODE(Bounce), CODE(Merge), CODE(Reflect), CODE(Settle), CODE(SettleMirror),
    CODE(Blur), CODE(BlurMirror), CODE(GlowDown), CODE(GlowUp), CODE(Mood), CODE(Beams), CODE(Compose), CODE(Remember), CODE(Upscale), CODE(Motion), CODE(Finish)
#undef CODE
};
struct Constants {
    UINT size[2], half[2];
    UINT frame, cameraKnown, rays, steps;
    float light, shade, reflections, haze;
    float beams, glow, grade, sharpness;
    float saturation, contrast, exposure; UINT reset;
    float projection[4];
    UINT flipped, positionAt, blurStep, level;
    UINT cameraAt, scale, lightKnown, moved;
    float shift[2], depthPart[2];
    UINT out[2], upscaled, surfaceKnown;
    UINT traced, flaming, spare[2];
};
static_assert(sizeof(Constants) == 176);

// The family, the format to read it with and the format to write it with.
bool PictureFormats(DXGI_FORMAT format, DXGI_FORMAT& family, DXGI_FORMAT& plain) {
    switch (format) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            family = DXGI_FORMAT_R8G8B8A8_TYPELESS; plain = DXGI_FORMAT_R8G8B8A8_UNORM; return true;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            family = DXGI_FORMAT_B8G8R8A8_TYPELESS; plain = DXGI_FORMAT_B8G8R8A8_UNORM; return true;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM:
            family = DXGI_FORMAT_R10G10B10A2_TYPELESS; plain = DXGI_FORMAT_R10G10B10A2_UNORM; return true;
        default: return false;
    }
}
bool DepthFormats(DXGI_FORMAT format, DXGI_FORMAT& family, DXGI_FORMAT& plain) {
    switch (format) {
        case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: case DXGI_FORMAT_R24_UNORM_X8_TYPELESS:
            family = DXGI_FORMAT_R24G8_TYPELESS; plain = DXGI_FORMAT_R24_UNORM_X8_TYPELESS; return true;
        case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R32_FLOAT:
            family = DXGI_FORMAT_R32_TYPELESS; plain = DXGI_FORMAT_R32_FLOAT; return true;
        case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
            family = DXGI_FORMAT_R32G8X24_TYPELESS; plain = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; return true;
        case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM:
            family = DXGI_FORMAT_R16_TYPELESS; plain = DXGI_FORMAT_R16_UNORM; return true;
        default: return false;
    }
}
float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
}

bool FindCamera(const float* data, size_t floats, float aspect, CameraSource& found) {
    for (size_t at = 0; at + 16 <= floats; at += 4) {
        const float* m = data + at;
        if (!std::all_of(m, m + 16, [](float v) { return std::isfinite(v) && std::abs(v) < 1e7f; })) continue;
        for (int flipped = 0; flipped < 2; ++flipped) {
            float row[4][4];  // what makes clip x, y, z and w
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) row[i][k] = flipped ? m[i * 4 + k] : m[k * 4 + i];
            const float x = std::sqrt(Dot(row[0], row[0])), y = std::sqrt(Dot(row[1], row[1]));
            const float z = std::sqrt(Dot(row[2], row[2])), w = std::sqrt(Dot(row[3], row[3]));
            if (std::abs(w - 1.0f) > 2e-3f || x < 0.15f || x > 12.0f || y < 0.15f || y > 20.0f) continue;
            if (std::abs(Dot(row[0], row[1])) > 4e-3f * x * y || std::abs(Dot(row[0], row[3])) > 4e-3f * x ||
                std::abs(Dot(row[1], row[3])) > 4e-3f * y || std::abs(y / x / aspect - 1.0f) > 0.04f) continue;
            const float scale = Dot(row[2], row[3]);
            if (z > 1e-4f && std::abs(std::abs(scale) - z) > 4e-3f * z + 1e-4f) continue;
            const float offset = row[2][3] - scale * row[3][3];
            if (std::abs(offset) < 1e-3f || std::abs(scale) > 2.0f) continue;
            CameraSource result;
            result.known = true; result.at = static_cast<UINT>(at * 4); result.flipped = flipped != 0;
            result.tanX = 1.0f / x; result.tanY = 1.0f / y; result.scale = scale; result.offset = offset;
            result.mirrored = row[0][0] * (row[1][1] * row[3][2] - row[1][2] * row[3][1]) - row[0][1] * (row[1][0] * row[3][2] - row[1][2] * row[3][0]) +
                              row[0][2] * (row[1][0] * row[3][1] - row[1][1] * row[3][0]) < 0.0f;
            // Without a position in the matrix, the engine keeps it right behind.
            float position[3];
            for (int k = 0; k < 3; ++k)
                position[k] = -(row[0][k] * row[0][3] / (x * x) + row[1][k] * row[1][3] / (y * y) + row[3][k] * row[3][3]);
            if (std::sqrt(Dot(position, position)) < 1.0f && at + 24 <= floats) {
                const auto away = [](const float* v) { const float l = Dot(v, v); return std::isfinite(l) && l > 1.0f && l < 1e13f; };
                result.position = away(m + 20) ? 1 : away(m + 16) ? 2 : 0;
            }
            found = result;
            return true;
        }
    }
    return false;
}

bool Effects::Fail(const char* what, HRESULT code) {
    char text[96]; snprintf(text, sizeof text, "%s (0x%08lx)", what, static_cast<unsigned long>(code));
    error_ = text;
    return false;
}

bool Effects::Make(ID3D11Device* device, Image& image, UINT width, UINT height, DXGI_FORMAT format) {
    image = {};
    image.width = std::max(width, 1u); image.height = std::max(height, 1u);
    const CD3D11_TEXTURE2D_DESC desc(format, image.width, image.height, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS);
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &image.texture);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(image.texture.Get(), nullptr, &image.view);
    if (SUCCEEDED(hr)) hr = device->CreateUnorderedAccessView(image.texture.Get(), nullptr, &image.write);
    return SUCCEEDED(hr) || Fail("An image could not be created", hr);
}

bool Effects::Make(ID3D11Device* device, List& list, UINT stride, UINT count) {
    list = {};
    const CD3D11_BUFFER_DESC desc(stride * count, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, D3D11_USAGE_DEFAULT, 0,
                                  D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride);
    HRESULT hr = device->CreateBuffer(&desc, nullptr, &list.buffer);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(list.buffer.Get(), nullptr, &list.view);
    if (SUCCEEDED(hr)) hr = device->CreateUnorderedAccessView(list.buffer.Get(), nullptr, &list.write);
    return SUCCEEDED(hr) || Fail("A list could not be created", hr);
}

bool Effects::Setup(ID3D11Device* device) {
    if (device_.Get() == device) return true;
    *this = {};
    for (int i = 0; i < Count; ++i)
        if (const HRESULT hr = device->CreateComputeShader(codes[i].data, codes[i].size, nullptr, &shaders_[i]); FAILED(hr))
            return Fail("A shader could not be created", hr);
    const CD3D11_BUFFER_DESC constants(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    HRESULT hr = device->CreateBuffer(&constants, nullptr, &constants_);
    CD3D11_SAMPLER_DESC sampler{CD3D11_DEFAULT{}};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sampler, &linear_);
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sampler, &point_);
    for (auto& timer : timers_) {
        const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
        if (SUCCEEDED(hr)) hr = device->CreateQuery(&disjoint, &timer.disjoint);
        if (SUCCEEDED(hr)) hr = device->CreateQuery(&stamp, &timer.start);
        if (SUCCEEDED(hr)) hr = device->CreateQuery(&stamp, &timer.end);
    }
    if (FAILED(hr)) return Fail("The effects could not be set up", hr);
    for (int i = 0; i < 2; ++i) if (!Make(device, cameras_[i], 80, 2) || !Make(device, mood_[i], 4, 1) || !Make(device, match_[i], 4, 1)) return false;
    device_ = device;
    return true;
}

bool Effects::Resize(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& picture, const D3D11_TEXTURE2D_DESC& depth, UINT scale) {
    if (std::memcmp(&picture, &pictureDesc_, sizeof picture) == 0 && std::memcmp(&depth, &depthDesc_, sizeof depth) == 0 && scale == scale_) return true;
    pictureDesc_ = {}; depthDesc_ = {}; reset_ = true; scale_ = scale;
    DXGI_FORMAT family{}, plain{};
    if (!PictureFormats(picture.Format, family, plain) || picture.SampleDesc.Count != 1) return Fail("Unsupported picture format", picture.Format);
    const UINT w = picture.Width, h = picture.Height, hw = (w + scale - 1) / scale, hh = (h + scale - 1) / scale;
    const UINT gw = (w + 1) / 2, gh = (h + 1) / 2;   // glow starts at half the size either way
    CD3D11_TEXTURE2D_DESC desc(family, w, h, 1, 1, D3D11_BIND_SHADER_RESOURCE);
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, before_.ReleaseAndGetAddressOf());
    const CD3D11_SHADER_RESOURCE_VIEW_DESC read(D3D11_SRV_DIMENSION_TEXTURE2D, plain);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(before_.Get(), &read, beforeView_.ReleaseAndGetAddressOf());
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&desc, nullptr, result_.ReleaseAndGetAddressOf());
    const CD3D11_UNORDERED_ACCESS_VIEW_DESC write(D3D11_UAV_DIMENSION_TEXTURE2D, plain);
    if (SUCCEEDED(hr)) hr = device->CreateUnorderedAccessView(result_.Get(), &write, resultWrite_.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(result_.Get(), &read, resultView_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return Fail("The picture could not be copied", hr);
    if (!DepthFormats(depth.Format, family, plain)) return Fail("Unsupported depth format", depth.Format);
    desc = CD3D11_TEXTURE2D_DESC(family, depth.Width, depth.Height, depth.ArraySize, depth.MipLevels, D3D11_BIND_SHADER_RESOURCE);
    desc.SampleDesc = depth.SampleDesc;
    // Multisampled depth can only be copied between depth textures.
    if (depth.SampleDesc.Count > 1) desc.BindFlags |= D3D11_BIND_DEPTH_STENCIL;
    hr = device->CreateTexture2D(&desc, nullptr, depthCopy_.ReleaseAndGetAddressOf());
    const CD3D11_SHADER_RESOURCE_VIEW_DESC depthRead(depth.SampleDesc.Count > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D, plain, 0, 1);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(depthCopy_.Get(), &depthRead, depthView_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return Fail("The depth could not be copied", hr);

    constexpr auto light = DXGI_FORMAT_R16G16B16A16_FLOAT; constexpr auto color = DXGI_FORMAT_R11G11B10_FLOAT;
    const auto drawable = [&](Image& image, ComPtr<ID3D11RenderTargetView>& target, UINT width, UINT height) {
        image = {}; image.width = width; image.height = height;
        const CD3D11_TEXTURE2D_DESC one(light, width, height, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&one, nullptr, &image.texture);
        if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(image.texture.Get(), nullptr, &image.view);
        if (SUCCEEDED(hr)) hr = device->CreateRenderTargetView(image.texture.Get(), nullptr, target.ReleaseAndGetAddressOf());
    };
    drawable(moves_, movesTarget_, w, h); drawable(flames_, flamesTarget_, hw, hh);
    if (FAILED(hr)) return Fail("An image could not be created", hr);
    bool ok = Make(device, distance_, w, h, DXGI_FORMAT_R32_FLOAT) && Make(device, halfColor_, hw, hh, color) && Make(device, normal_, hw, hh, light) &&
              Make(device, rays_, hw, hh, light) && Make(device, merged_, hw, hh, light) && Make(device, mirrorRays_, hw, hh, light) && Make(device, cleanMirror_, hw, hh, light) &&
              Make(device, shine_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM) && Make(device, fake_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM) && Make(device, polish_, hw, hh, light) && Make(device, reach_, hw, hh, DXGI_FORMAT_R16_FLOAT) &&
              Make(device, motion_, w, h, DXGI_FORMAT_R16G16_FLOAT) &&
              Make(device, average_, gw / 8, gh / 8, color) && Make(device, beams_, gw / 2, gh / 2, color) && Make(device, small_, gw, gh, color);
    for (int i = 0; i < 2 && ok; ++i)
        ok = Make(device, halfDistance_[i], hw, hh, DXGI_FORMAT_R32_FLOAT) && Make(device, light_[i], hw, hh, light) && Make(device, mirror_[i], hw, hh, light) &&
             Make(device, age_[i], hw, hh, DXGI_FORMAT_R8_UNORM) && Make(device, mirrorAge_[i], hw, hh, DXGI_FORMAT_R8_UNORM) &&
             Make(device, clean_[i], hw, hh, light) && Make(device, memory_[i], hw, hh, color);
    for (UINT i = 0; i < 6 && ok; ++i) ok = Make(device, glowDown_[i], gw >> (i + 1), gh >> (i + 1), color) && Make(device, glowUp_[i], gw >> (i + 1), gh >> (i + 1), color);
    for (UINT i = 0; i < 5 && ok; ++i) ok = Make(device, averageDown_[i], gw >> (i + 1), gh >> (i + 1), color);
    if (!ok) return false;
    pictureDesc_ = picture; depthDesc_ = depth;
    return true;
}

// What upscaling needs in the size of the window.
bool Effects::ResizeWindow(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& window) {
    if (std::memcmp(&window, &windowDesc_, sizeof window) == 0) return true;
    windowDesc_ = {}; bigReset_ = true;
    DXGI_FORMAT family{}, plain{};
    if (!PictureFormats(window.Format, family, plain) || window.SampleDesc.Count != 1) return Fail("Unsupported window format", window.Format);
    const CD3D11_TEXTURE2D_DESC desc(family, window.Width, window.Height, 1, 1, D3D11_BIND_UNORDERED_ACCESS);
    const CD3D11_UNORDERED_ACCESS_VIEW_DESC write(D3D11_UAV_DIMENSION_TEXTURE2D, plain);
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, window_.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreateUnorderedAccessView(window_.Get(), &write, windowWrite_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return Fail("The window could not be copied", hr);
    for (auto& big : big_) if (!Make(device, big, window.Width, window.Height, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    windowDesc_ = window;
    return true;
}

void Effects::Run(ID3D11DeviceContext* context, int shader, UINT width, UINT height,
                  std::initializer_list<ID3D11ShaderResourceView*> in, std::initializer_list<ID3D11UnorderedAccessView*> out) {
    D3D11_MAPPED_SUBRESOURCE map{};
    if (SUCCEEDED(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        std::memcpy(map.pData, constant_, sizeof(Constants)); context->Unmap(constants_.Get(), 0);
    }
    ID3D11ShaderResourceView* noViews[16]{}; ID3D11UnorderedAccessView* noWrites[2]{};
    context->CSSetUnorderedAccessViews(0, 2, noWrites, nullptr);
    context->CSSetShaderResources(0, 16, noViews);
    context->CSSetShaderResources(0, static_cast<UINT>(in.size()), in.begin());
    context->CSSetUnorderedAccessViews(0, static_cast<UINT>(out.size()), out.begin(), nullptr);
    context->CSSetShader(shaders_[shader].Get(), nullptr, 0);
    context->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
}

// The game's light values as a texture of ours. Without them the glow is guessed from the picture.
bool Effects::CopyLight(ID3D11DeviceContext* context, ID3D11Texture2D* light, const D3D11_TEXTURE2D_DESC& picture) {
    if (!light) return false;
    D3D11_TEXTURE2D_DESC desc{}, have{}; light->GetDesc(&desc);
    if (lightCopy_) lightCopy_->GetDesc(&have);
    // only values that line up with the picture and can be brighter than white
    if (desc.Width < picture.Width || desc.Height < picture.Height || desc.ArraySize != 1 ||
        (desc.Format != DXGI_FORMAT_R16G16B16A16_FLOAT && desc.Format != DXGI_FORMAT_R11G11B10_FLOAT && desc.Format != DXGI_FORMAT_R32G32B32A32_FLOAT)) return false;
    const UINT samples = desc.SampleDesc.Count;
    if (have.Width != desc.Width || have.Height != desc.Height || have.Format != desc.Format) {
        ComPtr<ID3D11Device> device; context->GetDevice(&device);
        const CD3D11_TEXTURE2D_DESC copy(desc.Format, desc.Width, desc.Height, 1, 1, D3D11_BIND_SHADER_RESOURCE);
        if (FAILED(device->CreateTexture2D(&copy, nullptr, lightCopy_.ReleaseAndGetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(lightCopy_.Get(), nullptr, lightView_.ReleaseAndGetAddressOf()))) { lightCopy_.Reset(); return false; }
    }
    if (samples > 1) context->ResolveSubresource(lightCopy_.Get(), 0, light, 0, desc.Format);
    else context->CopySubresourceRegion(lightCopy_.Get(), 0, 0, 0, 0, light, 0, nullptr);
    return true;
}

bool Effects::Render(ID3D11DeviceContext* context, ID3D11Texture2D* picture, ID3D11Texture2D* depth, ID3D11Texture2D* sceneLight,
                     ID3D11Buffer* camera, const CameraSource& source, const Options& options, RayTracer* tracer, const Drawing& drawing, const Surfaces::Images* surfaces, Flames* flames) {
    ComPtr<ID3D11Device> device; context->GetDevice(&device);
    D3D11_TEXTURE2D_DESC pictureDesc{}, depthDesc{}; picture->GetDesc(&pictureDesc); depth->GetDesc(&depthDesc);
    // With ray tracing every pixel gets its own light, not every second one.
    const bool known = source.known && camera;
    D3D11_TEXTURE2D_DESC windowDesc{}; if (drawing.window) drawing.window->GetDesc(&windowDesc);
    const UINT partWidth = drawing.width ? std::min(drawing.width, depthDesc.Width) : depthDesc.Width, partHeight = drawing.height ? std::min(drawing.height, depthDesc.Height) : depthDesc.Height;
    const bool moving = tracer && tracer->Ready() && known;             // what moves is known
    bool traced = moving && tracer->Rays();
    const UINT scale = 2;
    if (!Setup(device.Get()) || !Resize(device.Get(), pictureDesc, depthDesc, scale)) return false;
    if (drawing.window && !ResizeWindow(device.Get(), windowDesc)) return false;

    if (known && cameraBuffer_.Get() != camera) {
        D3D11_BUFFER_DESC desc{}; camera->GetDesc(&desc);
        D3D11_SHADER_RESOURCE_VIEW_DESC view{}; view.Format = DXGI_FORMAT_R32_TYPELESS; view.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        view.BufferEx.NumElements = desc.ByteWidth / 4; view.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        if (const HRESULT hr = device->CreateShaderResourceView(camera, &view, cameraView_.ReleaseAndGetAddressOf()); FAILED(hr)) return Fail("The camera could not be read", hr);
        cameraBuffer_ = camera;
    }

    // Everything the game set for its own compute shaders comes back afterwards.
    ComPtr<ID3D11ComputeShader> oldShader; ComPtr<ID3D11Buffer> oldConstants; ComPtr<ID3D11SamplerState> oldSamplers[2];
    ID3D11ShaderResourceView* oldViews[16]{}; ID3D11UnorderedAccessView* oldWrites[Fsr::kWrites]{};
    ID3D11ClassInstance* instances[256]; UINT instanceCount = 256;
    context->CSGetShader(&oldShader, instances, &instanceCount);
    context->CSGetConstantBuffers(0, 1, &oldConstants); context->CSGetShaderResources(0, 16, oldViews);
    context->CSGetUnorderedAccessViews(0, Fsr::kWrites, oldWrites);
    for (UINT i = 0; i < 2; ++i) context->CSGetSamplers(i, 1, &oldSamplers[i]);

    auto& timer = timers_[frame_ % timers_.size()];
    bool measure = true;
    if (timer.waiting) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info{}; UINT64 a = 0, b = 0;
        measure = context->GetData(timer.disjoint.Get(), &info, sizeof info, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
        if (measure && !info.Disjoint &&
            context->GetData(timer.start.Get(), &a, sizeof a, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            context->GetData(timer.end.Get(), &b, sizeof b, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && b > a) {
            const float now = static_cast<float>(1000.0 * static_cast<double>(b - a) / static_cast<double>(info.Frequency));
            milliseconds_ = milliseconds_ > 0.0f ? milliseconds_ * 0.95f + now * 0.05f : now;
        }
    }
    if (measure) { context->Begin(timer.disjoint.Get()); context->End(timer.start.Get()); }

    context->CopyResource(before_.Get(), picture);
    context->CopyResource(depthCopy_.Get(), depth);
    // The light values only line up when the picture has the size the scene was drawn in.
    const bool lit = partWidth == pictureDesc.Width && partHeight == pictureDesc.Height && CopyLight(context, sceneLight, pictureDesc);
    ID3D11Buffer* constants = constants_.Get(); context->CSSetConstantBuffers(0, 1, &constants);
    ID3D11SamplerState* samplers[2] = {linear_.Get(), point_.Get()}; context->CSSetSamplers(0, 2, samplers);

    const UINT w = pictureDesc.Width, h = pictureDesc.Height, hw = halfColor_.width, hh = halfColor_.height;
    const int now = static_cast<int>(frame_ & 1), last = now ^ 1;
    constexpr UINT rays[] = {2, 4, 8}, steps[] = {12, 16, 22};
    const int quality = std::clamp(options.quality, 0, 2);
    Constants c{};
    c.size[0] = w; c.size[1] = h; c.half[0] = hw; c.half[1] = hh;
    c.frame = static_cast<UINT>(frame_ & 0xffff); c.cameraKnown = known; c.rays = rays[quality]; c.steps = steps[quality];
    c.light = options.light; c.shade = options.shade; c.reflections = options.reflections; c.haze = options.haze;
    c.beams = options.beams; c.glow = options.glow; c.grade = options.grade; c.sharpness = options.sharpness;
    c.saturation = options.saturation; c.contrast = options.contrast; c.exposure = options.exposure; c.reset = reset_;
    c.projection[0] = source.tanX; c.projection[1] = source.tanY; c.projection[2] = source.scale; c.projection[3] = source.offset;
    c.flipped = source.flipped; c.positionAt = source.position; c.cameraAt = source.at;
    c.scale = scale; c.lightKnown = lit; c.moved = moving;
    c.depthPart[0] = static_cast<float>(partWidth); c.depthPart[1] = static_cast<float>(partHeight);
    c.shift[0] = 2.0f * drawing.moveX / static_cast<float>(partWidth); c.shift[1] = -2.0f * drawing.moveY / static_cast<float>(partHeight);
    c.out[0] = windowDesc.Width; c.out[1] = windowDesc.Height; c.upscaled = drawing.window != nullptr; c.surfaceKnown = surfaces != nullptr;
    const auto set = [&] { std::memcpy(constant_, &c, sizeof c); };
    set();

    auto* cam = cameras_[now].view.Get(); auto* z = halfDistance_[now].view.Get(); auto* n = normal_.view.Get();
    Run(context, PrepareCamera, 1, 1, {known ? cameraView_.Get() : nullptr, cameras_[last].view.Get()}, {cameras_[now].write.Get()});
    Run(context, depthDesc.SampleDesc.Count > 1 ? DistanceMsaa : Distance, w, h, {cam, depthView_.Get()}, {distance_.write.Get()});
    if (moving) {
        ID3D11ShaderResourceView* noViews[16]{}; ID3D11UnorderedAccessView* none[2]{};
        context->CSSetUnorderedAccessViews(0, 2, none, nullptr); context->CSSetShaderResources(0, 16, noViews);
        tracer->DrawMoves(movesTarget_.Get(), distance_.view.Get(), {drawing.moveX * static_cast<float>(w) / static_cast<float>(partWidth), drawing.moveY * static_cast<float>(h) / static_cast<float>(partHeight),
                           static_cast<float>(w), static_cast<float>(h), 0, 1});
        if (!traced) tracer->FinishPicture(cam);
    }
    if (lit) Run(context, Match, 1, 1, {cam, nullptr, beforeView_.Get(), lightView_.Get(), match_[last].view.Get()}, {match_[now].write.Get()});
    Run(context, Shrink, hw, hh, {cam, distance_.view.Get(), beforeView_.Get(), lit ? lightView_.Get() : nullptr, lit ? match_[now].view.Get() : nullptr}, {halfDistance_[now].write.Get(), halfColor_.write.Get()});
    Run(context, Normals, hw, hh, {cam, distance_.view.Get(), moves_.view.Get()}, {normal_.write.Get()});
    if (surfaces) Run(context, Surface, w, h, {cam, distance_.view.Get(), surfaces->facing, surfaces->gray, surfaces->black, surfaces->gloss, surfaces->plain, lit ? lightView_.Get() : nullptr, moves_.view.Get(), n, halfColor_.view.Get()},
                      {shine_.write.Get(), fake_.write.Get()});
    else Run(context, Surface, w, h, {cam, distance_.view.Get(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, moves_.view.Get(), n, halfColor_.view.Get()}, {shine_.write.Get(), fake_.write.Get()});
    Run(context, Polish, hw, hh, {cam, z, surfaces ? surfaces->facing : nullptr, n, shine_.view.Get(), fake_.view.Get()}, {polish_.write.Get()});
    if (flames && known && surfaces) {
        ID3D11ShaderResourceView* noViews[16]{}; ID3D11UnorderedAccessView* none[2]{};
        context->CSSetUnorderedAccessViews(0, 2, none, nullptr); context->CSSetShaderResources(0, 16, noViews);
        c.flaming = flames->Mirror(context, cam, fake_.view.Get(), flamesTarget_.Get(), c.depthPart, c.size, scale);
    }
    auto* polish = polish_.view.Get(); auto* reach = reach_.view.Get();
    auto* rayLight = rays_.view.Get(); auto* rayMirror = mirrorRays_.view.Get();
    if (traced) {
        ID3D11ShaderResourceView* noViews[16]{}; ID3D11UnorderedAccessView* none[2]{};
        context->CSSetUnorderedAccessViews(0, 2, none, nullptr); context->CSSetShaderResources(0, 16, noViews);
        traced = tracer->Trace(cam, {halfDistance_[now].texture.Get(), normal_.texture.Get(), halfColor_.texture.Get(), memory_[last].texture.Get(), polish_.texture.Get()}, hw, hh, scale, w, h, options.quality > 3 ? 6 : 2, source.mirrored, reset_);
    }
    if (traced) {
        c.rays = 4; set();
        Run(context, Bounce, hw, hh, {cam, z, n, halfColor_.view.Get(), memory_[last].view.Get()}, {rays_.write.Get()});
        c.rays = rays[quality]; set();
        Run(context, Merge, hw, hh, {cam, z, n, tracer->Light(), rays_.view.Get()}, {merged_.write.Get()});
        rayLight = merged_.view.Get();
    } else {
        Run(context, Bounce, hw, hh, {cam, z, n, halfColor_.view.Get(), memory_[last].view.Get()}, {rays_.write.Get()});
    }
    c.traced = traced; set();
    Run(context, Reflect, hw, hh, {cam, z, n, halfColor_.view.Get(), traced ? tracer->Mirror() : nullptr, traced ? tracer->Reach() : nullptr, nullptr, moves_.view.Get(), polish, flames_.view.Get()}, {mirrorRays_.write.Get(), reach_.write.Get()});
    c.level = 0; set();
    Run(context, Settle, hw, hh, {cam, z, n, rayLight, light_[last].view.Get(), halfDistance_[last].view.Get(), age_[last].view.Get(), moves_.view.Get()},
        {light_[now].write.Get(), age_[now].write.Get()});
    Run(context, SettleMirror, hw, hh, {cam, z, n, rayMirror, mirror_[last].view.Get(), halfDistance_[last].view.Get(), mirrorAge_[last].view.Get(), moves_.view.Get(), polish, reach},
        {mirror_[now].write.Get(), mirrorAge_[now].write.Get()});
    ID3D11ShaderResourceView* from = light_[now].view.Get();
    for (UINT pass = 0; pass < 4; ++pass) {
        c.blurStep = 1u << pass; set();
        Run(context, Blur, hw, hh, {cam, z, n, from}, {clean_[pass & 1].write.Get()});
        from = clean_[pass & 1].view.Get();
    }
    auto* light = from;
    c.blurStep = 1; set();
    Run(context, BlurMirror, hw, hh, {cam, z, n, mirror_[now].view.Get(), nullptr, nullptr, nullptr, nullptr, polish}, {clean_[0].write.Get()});     // the light is in the other one
    c.blurStep = 3; set();
    Run(context, BlurMirror, hw, hh, {cam, z, n, clean_[0].view.Get(), nullptr, nullptr, nullptr, nullptr, polish}, {cleanMirror_.write.Get()});

    auto* color = halfColor_.view.Get();
    if (scale == 1) {
        c.level = 9; set();
        Run(context, GlowDown, small_.width, small_.height, {cam, color}, {small_.write.Get()});
        color = small_.view.Get();
    }
    from = color;
    for (UINT i = 0; i < 6; ++i) {
        c.level = i; set();
        Run(context, GlowDown, glowDown_[i].width, glowDown_[i].height, {cam, from, nullptr, z}, {glowDown_[i].write.Get()});
        from = glowDown_[i].view.Get();
    }
    c.level = 0; set();
    from = glowDown_[5].view.Get();
    for (int i = 4; i >= 0; --i) {
        Run(context, GlowUp, glowUp_[i].width, glowUp_[i].height, {cam, glowDown_[i].view.Get(), from}, {glowUp_[i].write.Get()});
        from = glowUp_[i].view.Get();
    }
    c.level = 1; set();
    from = color;
    for (auto& level : averageDown_) {
        Run(context, GlowDown, level.width, level.height, {cam, from}, {level.write.Get()});
        from = level.view.Get();
    }
    Run(context, GlowUp, average_.width, average_.height, {cam, averageDown_[2].view.Get(), averageDown_[4].view.Get()}, {average_.write.Get()});
    Run(context, Mood, 1, 1, {cam, averageDown_[4].view.Get(), mood_[last].view.Get()}, {mood_[now].write.Get()});
    Run(context, Beams, beams_.width, beams_.height, {cam, glowDown_[2].view.Get(), nullptr, z}, {beams_.write.Get()});

    Run(context, Compose, w, h, {cam, distance_.view.Get(), beforeView_.Get(), n, z, light, cleanMirror_.view.Get(), glowUp_[0].view.Get(),
                                 glowUp_[3].view.Get(), beams_.view.Get(), average_.view.Get(), mood_[now].view.Get(), shine_.view.Get(), fake_.view.Get()}, {resultWrite_.Get()});
    Run(context, Remember, hw, hh, {cam, halfColor_.view.Get(), nullptr, nullptr, z, light}, {memory_[now].write.Get()});
    if (drawing.window) {
        c.reset = reset_ || bigReset_; set();
        bool done = false;
        if (options.upscale == 2 && !noFsr_) {
            Run(context, Motion, w, h, {cam, distance_.view.Get(), nullptr, nullptr, nullptr, nullptr, nullptr, moves_.view.Get()}, {motion_.write.Get()});
            const Fsr::Picture input{resultView_.Get(), distance_.view.Get(), motion_.view.Get(), w, h, windowDesc.Width, windowDesc.Height,
                                     drawing.moveX, drawing.moveY, source.tanX, source.tanY, std::min(options.sharpness + 0.3f, 1.0f), c.reset != 0};
            done = fsr_.Run(context, input, windowWrite_.Get());
            noFsr_ = !done;                         // our own upscaling goes on in its place
            context->CSSetConstantBuffers(0, 1, &constants); context->CSSetSamplers(0, 2, samplers);
        }
        if (!done) {
            Run(context, Upscale, windowDesc.Width, windowDesc.Height, {cam, distance_.view.Get(), resultView_.Get(), nullptr, big_[last].view.Get(), halfDistance_[last].view.Get(), nullptr, moves_.view.Get()},
                {big_[now].write.Get()});
            c.size[0] = windowDesc.Width; c.size[1] = windowDesc.Height; c.sharpness = std::min(options.sharpness + 0.3f, 1.2f); set();
            Run(context, Finish, windowDesc.Width, windowDesc.Height, {cam, nullptr, big_[now].view.Get()}, {windowWrite_.Get()});
        }
        context->CopyResource(drawing.window, window_.Get());
        bigReset_ = false;
    } else {
        context->CopyResource(picture, result_.Get());
        bigReset_ = true;
    }
    if (measure) { context->End(timer.end.Get()); context->End(timer.disjoint.Get()); timer.waiting = true; }

    ID3D11UnorderedAccessView* noWrites[Fsr::kWrites]{}; context->CSSetUnorderedAccessViews(0, Fsr::kWrites, noWrites, nullptr);
    context->CSSetShaderResources(0, 16, oldViews); context->CSSetUnorderedAccessViews(0, Fsr::kWrites, oldWrites, nullptr);
    ID3D11Buffer* back = oldConstants.Get(); context->CSSetConstantBuffers(0, 1, &back);
    for (UINT i = 0; i < 2; ++i) { ID3D11SamplerState* s = oldSamplers[i].Get(); context->CSSetSamplers(i, 1, &s); }
    context->CSSetShader(oldShader.Get(), instances, instanceCount);
    for (UINT i = 0; i < instanceCount; ++i) instances[i]->Release();
    for (auto* view : oldViews) if (view) view->Release();
    for (auto* view : oldWrites) if (view) view->Release();
    reset_ = false; ++frame_;
    return true;
}
}
