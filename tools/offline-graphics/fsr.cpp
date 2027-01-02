#include "fsr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "fsrshaders.h"

namespace offline {
namespace {
enum Shader { Prepare, Farthest, Changes, Shading, Reactivity, Instability, Accumulate, Sharpen, Count };
struct Code { const BYTE* data; size_t size; };
const Code codes[Count] = {{g_Fsr0, sizeof g_Fsr0}, {g_Fsr1, sizeof g_Fsr1}, {g_Fsr2, sizeof g_Fsr2}, {g_Fsr3, sizeof g_Fsr3},
                           {g_Fsr4, sizeof g_Fsr4}, {g_Fsr5, sizeof g_Fsr5}, {g_Fsr6, sizeof g_Fsr6}, {g_Fsr7, sizeof g_Fsr7}};
struct Constants {
    INT size[2], lastSize[2], out[2], lastOut[2];
    float toDistance[4];                    // distance = [1] / (depth - [0]), and how wide the picture is at distance 1
    float move[2], lastMove[2], smaller[2];
    float steps, frame;                     // steps: after how many pictures the small shifts start over
    float near_, sharpness, spare[2];
};
static_assert(sizeof(Constants) == 96);
constexpr float kNear = 10.0f;
}

bool Fsr::Make(ID3D11Device* device, Image& image, UINT width, UINT height, DXGI_FORMAT format, UINT levels) {
    image = {};
    const CD3D11_TEXTURE2D_DESC desc(format, std::max(width, 1u), std::max(height, 1u), 1, levels, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS);
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &image.texture);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(image.texture.Get(), nullptr, &image.view);
    for (UINT i = 0; i < levels && SUCCEEDED(hr); ++i) {
        const CD3D11_UNORDERED_ACCESS_VIEW_DESC write(D3D11_UAV_DIMENSION_TEXTURE2D, format, i);
        hr = device->CreateUnorderedAccessView(image.texture.Get(), &write, &image.write[i]);
    }
    if (SUCCEEDED(hr)) return true;
    char text[64]; std::snprintf(text, sizeof text, "FSR image %d (0x%08lx)", static_cast<int>(format), static_cast<unsigned long>(hr)); error_ = text;
    return false;
}

void Fsr::Release() { *this = Fsr{}; }

bool Fsr::Setup(ID3D11Device* device, const Picture& p) {
    if (device != device_.Get()) {
        Release();
        HRESULT hr = S_OK;
        for (int i = 0; i < Count && SUCCEEDED(hr); ++i) hr = device->CreateComputeShader(codes[i].data, codes[i].size, nullptr, &shaders_[i]);
        const CD3D11_BUFFER_DESC constants(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
        if (SUCCEEDED(hr)) hr = device->CreateBuffer(&constants, nullptr, &constants_);
        CD3D11_SAMPLER_DESC smooth{CD3D11_DEFAULT{}}; smooth.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&smooth, &linear_);
        if (FAILED(hr)) { error_ = "FSR's shaders could not be created"; return false; }
        device_ = device;
    }
    if (p.width == width_ && p.height == height_ && p.outWidth == outWidth_ && p.outHeight == outHeight_) return true;
    width_ = 0; frame_ = 0;
    const UINT w = p.width, h = p.height;
    bool ok = Make(device, motion_, w, h, DXGI_FORMAT_R16G16_FLOAT) && Make(device, depth_, w, h, DXGI_FORMAT_R32_FLOAT) && Make(device, before_, w, h, DXGI_FORMAT_R32_UINT) &&
              Make(device, farthest_, w, h, DXGI_FORMAT_R16_FLOAT) && Make(device, farthestHalf_, w / 2, h / 2, DXGI_FORMAT_R16_FLOAT) &&
              Make(device, changes_, w / 2, h / 2, DXGI_FORMAT_R16G16_FLOAT, 3) && Make(device, shading_, w / 2, h / 2, DXGI_FORMAT_R8_UNORM) &&
              Make(device, masks_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM) && Make(device, instability_, w, h, DXGI_FORMAT_R16_FLOAT) &&
              Make(device, locks_, p.outWidth, p.outHeight, DXGI_FORMAT_R32_FLOAT);           // the only one that is read and written at once
    for (int i = 0; i < 2 && ok; ++i)
        ok = Make(device, luma_[i], w, h, DXGI_FORMAT_R16_FLOAT) && Make(device, known_[i], w, h, DXGI_FORMAT_R8_UNORM) &&
             Make(device, lumaHistory_[i], w, h, DXGI_FORMAT_R16G16B16A16_FLOAT) && Make(device, history_[i], p.outWidth, p.outHeight, DXGI_FORMAT_R16G16B16A16_FLOAT);
    if (!ok) return false;
    width_ = w; height_ = h; outWidth_ = p.outWidth; outHeight_ = p.outHeight;
    return true;
}

void Fsr::Pass(ID3D11DeviceContext* context, int shader, UINT width, UINT height, UINT group, std::initializer_list<ID3D11ShaderResourceView*> in, std::initializer_list<ID3D11UnorderedAccessView*> out) {
    ID3D11ShaderResourceView* noViews[16]{}; ID3D11UnorderedAccessView* noWrites[kWrites]{};
    context->CSSetUnorderedAccessViews(0, kWrites, noWrites, nullptr);
    context->CSSetShaderResources(0, 16, noViews);
    context->CSSetShaderResources(0, static_cast<UINT>(in.size()), in.begin());
    context->CSSetUnorderedAccessViews(0, static_cast<UINT>(out.size()), out.begin(), nullptr);
    context->CSSetShader(shaders_[shader].Get(), nullptr, 0);
    context->Dispatch((width + group - 1) / group, (height + group - 1) / group, 1);
}

bool Fsr::Run(ID3D11DeviceContext* context, const Picture& p, ID3D11UnorderedAccessView* window) {
    ComPtr<ID3D11Device> device; context->GetDevice(&device);
    if (!p.width || !p.height || !Setup(device.Get(), p)) return false;
    if (p.reset) frame_ = 0;
    const int now = turn_, last = !turn_;
    if (!frame_) {
        constexpr float nothing[4]{};
        for (auto* image : {&luma_[last], &known_[last], &lumaHistory_[last], &history_[last], &locks_}) context->ClearUnorderedAccessViewFloat(image->write[0].Get(), nothing);
        lastX_ = p.moveX; lastY_ = p.moveY;
    }
    constexpr UINT farAway[4]{};
    context->ClearUnorderedAccessViewUint(before_.write[0].Get(), farAway);

    const float ratio = static_cast<float>(p.outWidth) / static_cast<float>(p.width);
    Constants c{};
    for (auto* size : {c.size, c.lastSize}) { size[0] = static_cast<INT>(p.width); size[1] = static_cast<INT>(p.height); }
    for (auto* size : {c.out, c.lastOut}) { size[0] = static_cast<INT>(p.outWidth); size[1] = static_cast<INT>(p.outHeight); }
    c.toDistance[1] = kNear; c.toDistance[2] = p.tanX; c.toDistance[3] = p.tanY; c.near_ = kNear;
    c.move[0] = p.moveX; c.move[1] = p.moveY; c.lastMove[0] = lastX_; c.lastMove[1] = lastY_;
    c.smaller[0] = 1.0f / ratio; c.smaller[1] = static_cast<float>(p.height) / static_cast<float>(p.outHeight);
    c.steps = std::clamp(std::floor(8.0f * ratio * ratio + 0.5f), 8.0f, 72.0f); c.frame = static_cast<float>(frame_);
    c.sharpness = std::exp2(2.0f * std::clamp(p.sharpness, 0.0f, 1.0f) - 2.0f);
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) { error_ = "FSR's numbers could not be written"; return false; }
    std::memcpy(map.pData, &c, sizeof c); context->Unmap(constants_.Get(), 0);
    context->CSSetConstantBuffers(0, 1, constants_.GetAddressOf()); context->CSSetSamplers(0, 1, linear_.GetAddressOf());

    const auto w = p.width, h = p.height;
    Pass(context, Prepare, w, h, 8, {p.color, p.distance, p.motion},
         {motion_.write[0].Get(), depth_.write[0].Get(), before_.write[0].Get(), farthest_.write[0].Get(), luma_[now].write[0].Get()});
    Pass(context, Farthest, w, h, 8, {farthest_.view.Get(), luma_[now].view.Get()}, {farthestHalf_.write[0].Get()});
    Pass(context, Changes, w, h, 8, {luma_[now].view.Get(), luma_[last].view.Get(), motion_.view.Get()}, {changes_.write[0].Get(), changes_.write[1].Get(), changes_.write[2].Get()});
    Pass(context, Shading, w / 2, h / 2, 8, {changes_.view.Get()}, {shading_.write[0].Get()});
    Pass(context, Reactivity, w, h, 8, {before_.view.Get(), motion_.view.Get(), depth_.view.Get(), known_[last].view.Get(), shading_.view.Get(), luma_[now].view.Get()},
         {known_[now].write[0].Get(), masks_.write[0].Get(), locks_.write[0].Get()});
    Pass(context, Instability, w, h, 8, {motion_.view.Get(), masks_.view.Get(), luma_[now].view.Get(), lumaHistory_[last].view.Get(), farthestHalf_.view.Get()},
         {lumaHistory_[now].write[0].Get(), instability_.write[0].Get()});
    Pass(context, Accumulate, p.outWidth, p.outHeight, 8, {p.color, motion_.view.Get(), history_[last].view.Get(), masks_.view.Get(), farthestHalf_.view.Get(), instability_.view.Get()},
         {history_[now].write[0].Get(), locks_.write[0].Get()});
    Pass(context, Sharpen, p.outWidth, p.outHeight, 8, {history_[now].view.Get()}, {window});
    ID3D11UnorderedAccessView* noWrites[kWrites]{}; context->CSSetUnorderedAccessViews(0, kWrites, noWrites, nullptr);
    lastX_ = p.moveX; lastY_ = p.moveY; turn_ = !turn_; ++frame_;
    return true;
}
}
