#include "surface.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "rayshaders.h"

namespace offline {
namespace {
const GUID kKind{0x6c1a2b0e, 0x3f57, 0x4d0b, {0x9a, 0x41, 0x52, 0x53, 0x55, 0x45, 0x36, 0x03}};      // what a pixel shader gives
constexpr UINT kMostCopies = 6;
}

// A shader is a list of parts. One of them holds its steps as words, each step says how long it is.
Surfaces::Kind Surfaces::Read(const void* code, size_t size) {
    Kind kind; kind.clear = 1;
    const auto* bytes = static_cast<const uint8_t*>(code);
    const auto word = [&](size_t at) { uint32_t v = 0; if (at + 4 <= size) std::memcpy(&v, bytes + at, 4); return v; };
    if (!code || size < 36 || std::memcmp(bytes, "DXBC", 4) != 0) return {};
    const uint32_t parts = std::min(word(28), 64u);
    for (uint32_t i = 0; i < parts; ++i) {
        const size_t part = word(32 + i * 4);
        if (part + 16 > size || (std::memcmp(bytes + part, "SHEX", 4) != 0 && std::memcmp(bytes + part, "SHDR", 4) != 0)) continue;
        if (word(part + 8) >> 16 != 0) return {};                       // not a pixel shader
        const size_t start = part + 8, words = std::min<size_t>(word(part + 12), (size - start) / 4);
        const auto at = [&](size_t n) { return n < words ? word(start + n * 4) : 0u; };
        for (size_t n = 2; n < words;) {
            const uint32_t step = at(n), what = step & 0x7ff;
            const size_t length = what == 0x35 ? std::max(at(n + 1), 2u) : std::max((step >> 24) & 0x7fu, 1u);      // 0x35: a table of numbers
            size_t to = n + 1;
            for (uint32_t more = step; what != 0x35 && (more & 0x80000000u) && to < n + length; ++to) more = at(to);
            const uint32_t target = at(to);
            if (what == 0x58) {                                         // an image: 6 is a cube
                if (((step >> 11) & 31) == 6 && kind.count < 2) kind.cubes[kind.count++] = static_cast<uint8_t>(std::min(at(n + 2), 127u));
            } else if (what == 0x65) ++kind.images;                     // something it writes
            else if (what != 0x35 && (what < 0x58 || what > 0x6a) && ((target >> 12) & 0xff) == 2 && at(to + 1) == 2) {
                // Writes to the third image. Nearly every material writes zero there.
                const uint32_t from = at(to + 2);
                const bool zero = what == 0x36 && ((from >> 12) & 0xff) == 4 && !at(to + 3) && !at(to + 4) && !at(to + 5) && !at(to + 6);
                if (!zero) kind.clear = 0;
            }
            n += length;
        }
        return kind;
    }
    return {};
}

void Surfaces::Remember(ID3D11DeviceChild* shader, const void* code, SIZE_T size) {
    if (!shader || !code) return;
    const Kind kind = Read(code, size);
    if (kind.images) shader->SetPrivateData(kKind, sizeof kind, &kind);
}

bool Surfaces::Setup(ID3D11DeviceContext* context, const D3D11_TEXTURE2D_DESC& scene) {
    ComPtr<ID3D11Device> device; context->GetDevice(&device);
    if (device.Get() == device_ && scene.Width == size_.Width && scene.Height == size_.Height && scene.Format == size_.Format) return true;
    HRESULT hr = S_OK;
    if (device.Get() != device_) {
        grayCube_.Reset(); blackCube_.Reset(); nothing_.Reset();
        for (const bool gray : {true, false}) {
            const UINT color = gray ? 0xff808080u : 0xff000000u;
            const D3D11_SUBRESOURCE_DATA data{&color, 4, 4}, sides[6] = {data, data, data, data, data, data};
            const CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_R8G8B8A8_UNORM, 1, 1, 6, 1, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE, 0, 1, 0, D3D11_RESOURCE_MISC_TEXTURECUBE);
            ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&desc, sides, &texture);
            if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, &(gray ? grayCube_ : blackCube_));
        }
        constexpr D3D11_COMPARISON_FUNC orders[3] = {D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_EQUAL};
        for (int i = 0; i < 3; ++i) {
            CD3D11_DEPTH_STENCIL_DESC desc{CD3D11_DEFAULT{}}; desc.DepthFunc = orders[i]; desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            if (SUCCEEDED(hr)) hr = device->CreateDepthStencilState(&desc, same_[i].ReleaseAndGetAddressOf());
        }
        if (SUCCEEDED(hr)) hr = device->CreatePixelShader(g_Nothing, sizeof g_Nothing, nullptr, &nothing_);
    }
    device_ = nullptr;
    const struct { Target* target; DXGI_FORMAT format; } all[] = {{&facing_, DXGI_FORMAT_R10G10B10A2_UNORM}, {&gray_, DXGI_FORMAT_R16G16B16A16_FLOAT}, {&black_, DXGI_FORMAT_R16G16B16A16_FLOAT},
                                                                 {&gloss_, DXGI_FORMAT_R8G8B8A8_UNORM}, {&plain_, scene.Format}};
    for (const auto& one : all) {
        *one.target = {};
        const CD3D11_TEXTURE2D_DESC desc(one.format, scene.Width, scene.Height, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&desc, nullptr, &one.target->texture);
        if (SUCCEEDED(hr)) hr = device->CreateRenderTargetView(one.target->texture.Get(), nullptr, &one.target->write);
        if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(one.target->texture.Get(), nullptr, &one.target->view);
    }
    if (FAILED(hr)) { char text[80]; snprintf(text, sizeof text, "an image could not be created (0x%08lx)", static_cast<unsigned long>(hr)); error_ = text; broken_ = true; return false; }
    device_ = device.Get(); size_ = scene;
    return true;
}

// The game draws with one image. Ours are added behind it, so one draw fills them all.
bool Surfaces::Tie(ID3D11DeviceContext* context) {
    if (tied_) return true;
    ID3D11RenderTargetView* now[8]{}; context->OMGetRenderTargets(8, now, depth_.ReleaseAndGetAddressOf());
    scene_ = now[0];
    bool others = false; for (int i = 1; i < 8; ++i) others |= now[i] != nullptr;
    for (auto* view : now) if (view) view->Release();
    if (!scene_ || !depth_) return false;
    ComPtr<ID3D11Resource> resource; scene_->GetResource(&resource); ComPtr<ID3D11Texture2D> texture; D3D11_TEXTURE2D_DESC desc{};
    if (SUCCEEDED(resource.As(&texture))) texture->GetDesc(&desc);
    if (others || desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1) { error_ = others ? "the game keeps more than one image" : "the game's image has several samples"; broken_ = true; return false; }
    if (!Setup(context, desc)) return false;
    if (!used_) {
        constexpr float nothing[4]{};
        constexpr float dull[4] = {0, 0, 0, 1};
        for (auto* target : {&facing_, &gray_}) context->ClearRenderTargetView(target->write.Get(), nothing);
        context->ClearRenderTargetView(gloss_.write.Get(), dull);
        used_ = true; changed_ = false; counting_ = 0;
    }
    ID3D11RenderTargetView* all[4] = {scene_.Get(), facing_.write.Get(), gray_.write.Get(), gloss_.write.Get()};
    context->OMSetRenderTargets(4, all, depth_.Get());
    return tied_ = true;
}

void Surfaces::Untie(ID3D11DeviceContext* context) {
    if (!tied_) return;
    context->OMSetRenderTargets(1, scene_.GetAddressOf(), depth_.Get());
    tied_ = false;
}

// The picture as the game's materials made it, before light beams, smoke and the like are drawn over it.
void Surfaces::Copy(ID3D11DeviceContext* context) {
    if (!used_ || !changed_ || !scene_) return;
    ComPtr<ID3D11Resource> resource; scene_->GetResource(&resource);
    context->CopyResource(plain_.texture.Get(), resource.Get());
    changed_ = false; ++copies_;
}

// The game draws into something else now, or into the same image again.
void Surfaces::Leave(ID3D11DeviceContext* context) {
    if (!broken_) Copy(context);
    Targets();
}

void Surfaces::Before(ID3D11DeviceContext* context) {
    again_ = cover_ = glows_ = false;
    if (broken_) return;
    ComPtr<ID3D11PixelShader> pixel; context->PSGetShader(&pixel, nullptr, nullptr);
    if (pixel.Get() != pixel_ || !pixel) {
        pixel_ = pixel.Get(); UINT size = sizeof kind_;
        if (!pixel || FAILED(pixel->GetPrivateData(kKind, &size, &kind_)) || size != sizeof kind_) kind_ = {};
    }
    ComPtr<ID3D11BlendState> blend; float factor[4]; UINT mask = 0; context->OMGetBlendState(&blend, factor, &mask);
    if (!blend) { mix_ = Mix::Solid; bare_ = false; for (auto& l : loses_) l = false; }
    else if (blend.Get() != blend_) {
        D3D11_BLEND_DESC d{}; blend->GetDesc(&d); const auto& first = d.RenderTarget[0];
        mix_ = first.BlendEnable ? Mix::Blended : first.RenderTargetWriteMask & 7 ? Mix::Solid : Mix::Nothing;
        adds_ = first.DestBlend == D3D11_BLEND_ONE;
        bare_ = d.IndependentBlendEnable && !(d.RenderTarget[2].RenderTargetWriteMask & 7);      // what it writes besides the color gets lost
        for (int i = 0; i < 3; ++i) loses_[i] = d.IndependentBlendEnable && !(d.RenderTarget[i + 1].RenderTargetWriteMask & 7);
    }
    blend_ = blend.Get();
    ComPtr<ID3D11DepthStencilState> depth; UINT reference = 0; context->OMGetDepthStencilState(&depth, &reference);
    if (!depth) { deep_ = writes_ = true; order_ = 0; }
    else if (depth.Get() != depthState_) {
        D3D11_DEPTH_STENCIL_DESC d{}; depth->GetDesc(&d); deep_ = d.DepthEnable != FALSE; writes_ = d.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL;
        order_ = d.DepthFunc == D3D11_COMPARISON_LESS || d.DepthFunc == D3D11_COMPARISON_LESS_EQUAL ? 0 : d.DepthFunc == D3D11_COMPARISON_GREATER || d.DepthFunc == D3D11_COMPARISON_GREATER_EQUAL ? 1 : 2;
    }
    depthState_ = depth.Get();

    glows_ = mix_ == Mix::Blended && deep_ && !writes_ && order_ != 2;      // equal: more light on what is there already
    if (mix_ != Mix::Solid || !deep_ || kind_.images < 3) {
        if (mix_ == Mix::Blended && changed_ && copies_ < kMostCopies) Copy(context);
        Untie(context);
        // It says nothing about itself, but it hides what was there before. Otherwise a wheel would show the floor behind it.
        again_ = cover_ = used_ && deep_ && mix_ != Mix::Nothing && (mix_ == Mix::Solid || writes_);
        return;
    }
    ++drawn_; for (int i = 0; i < 3; ++i) lost_[i] += loses_[i];
    if (Tie(context)) again_ = kind_.count || !kind_.clear || kind_.images < 4 || bare_;
}

void Surfaces::After(ID3D11DeviceContext* context, const RayTracer::Call& call) {
    again_ = false;
    ComPtr<ID3D11BlendState> blend; float factor[4]; UINT mask = 0, reference = 0; ComPtr<ID3D11DepthStencilState> depth;
    context->OMGetBlendState(&blend, factor, &mask); context->OMGetDepthStencilState(&depth, &reference);
    context->OMSetBlendState(nullptr, nullptr, ~0u);
    if (cover_) {
        cover_ = false;
        ID3D11RenderTargetView* before[8]{}; ComPtr<ID3D11DepthStencilView> target; context->OMGetRenderTargets(8, before, &target);
        ComPtr<ID3D11Resource> resource; ComPtr<ID3D11Texture2D> image; D3D11_TEXTURE2D_DESC size{};
        if (target) { target->GetResource(&resource); if (SUCCEEDED(resource.As(&image))) image->GetDesc(&size); }
        if (size.Width == size_.Width && size.Height == size_.Height && size.SampleDesc.Count == 1) {
            ID3D11RenderTargetView* both[2] = {gray_.write.Get(), gloss_.write.Get()};
            ComPtr<ID3D11PixelShader> pixel; context->PSGetShader(&pixel, nullptr, nullptr);
            context->OMSetDepthStencilState(same_[2].Get(), 0); context->OMSetRenderTargets(2, both, target.Get()); context->PSSetShader(nothing_.Get(), nullptr, 0);
            call.Repeat(context);
            context->PSSetShader(pixel.Get(), nullptr, 0); context->OMSetRenderTargets(8, before, target.Get());
        }
        for (auto* view : before) if (view) view->Release();
        context->OMSetBlendState(blend.Get(), factor, mask); context->OMSetDepthStencilState(depth.Get(), reference);
        return;
    }
    if (kind_.count) {
        context->OMSetDepthStencilState(same_[order_].Get(), 0);
        ID3D11ShaderResourceView* was[2]{};
        for (int i = 0; i < kind_.count; ++i) context->PSGetShaderResources(kind_.cubes[i], 1, &was[i]);
        for (const bool gray : {true, false}) {
            ID3D11ShaderResourceView* cube = gray ? grayCube_.Get() : blackCube_.Get();
            for (int i = 0; i < kind_.count; ++i) context->PSSetShaderResources(kind_.cubes[i], 1, &cube);
            context->OMSetRenderTargets(1, (gray ? gray_ : black_).write.GetAddressOf(), depth_.Get());
            call.Repeat(context);
        }
        for (int i = 0; i < kind_.count; ++i) { context->PSSetShaderResources(kind_.cubes[i], 1, &was[i]); if (was[i]) was[i]->Release(); }
        changed_ = true; ++counting_;
    } else {
        // It covers what was there before, but says nothing about its own reflection or gloss.
        context->OMSetDepthStencilState(same_[2].Get(), 0);
        ID3D11RenderTargetView* both[2] = {kind_.clear && !bare_ ? nullptr : gray_.write.Get(), kind_.images < 4 || bare_ ? gloss_.write.Get() : nullptr};
        ComPtr<ID3D11PixelShader> pixel; context->PSGetShader(&pixel, nullptr, nullptr);
        context->OMSetRenderTargets(2, both, depth_.Get()); context->PSSetShader(nothing_.Get(), nullptr, 0);
        call.Repeat(context);
        context->PSSetShader(pixel.Get(), nullptr, 0);
    }
    ID3D11RenderTargetView* all[4] = {scene_.Get(), facing_.write.Get(), gray_.write.Get(), gloss_.write.Get()};
    context->OMSetRenderTargets(4, all, depth_.Get());
    context->OMSetBlendState(blend.Get(), factor, mask); context->OMSetDepthStencilState(depth.Get(), reference);
}

bool Surfaces::Finish(ID3D11DeviceContext* context, UINT width, UINT height, Images& images) {
    Untie(context);
    if (!used_ || broken_ || size_.Width != width || size_.Height != height) return false;
    Copy(context);
    images = {facing_.view.Get(), gray_.view.Get(), black_.view.Get(), gloss_.view.Get(), plain_.view.Get()};
    return true;
}
}
