#include "flames.h"

#include <algorithm>
#include <cstring>

#include "rayshaders.h"
#include "state.h"

namespace offline {
namespace {
struct Settings { float part[2]; UINT size[2], scale, unused[3]; };
}

bool Flames::Setup(ID3D11DeviceContext* context) {
    ComPtr<ID3D11Device> device; context->GetDevice(&device);
    if (device.Get() == device_) return true;
    *this = {}; device_ = device.Get();
    const CD3D11_BUFFER_DESC list(kCorners * 16, D3D11_BIND_STREAM_OUTPUT | D3D11_BIND_SHADER_RESOURCE), settings(sizeof(Settings), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    const CD3D11_SHADER_RESOURCE_VIEW_DESC view(D3D11_SRV_DIMENSION_BUFFER, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, kCorners);
    HRESULT hr = device->CreateBuffer(&list, nullptr, &list_);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(list_.Get(), &view, &listView_);
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&settings, nullptr, &settings_);
    if (SUCCEEDED(hr)) hr = device->CreateVertexShader(g_FlameVs, sizeof g_FlameVs, nullptr, &vertex_);
    if (SUCCEEDED(hr)) hr = device->CreatePixelShader(g_FlamePs, sizeof g_FlamePs, nullptr, &pixel_);
    // A flame is many pictures on top of each other, and every one shows the light of all of them. So the brightest counts, not the sum.
    CD3D11_BLEND_DESC blend{CD3D11_DEFAULT{}};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_MAX, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_MAX, D3D11_COLOR_WRITE_ENABLE_ALL};
    CD3D11_DEPTH_STENCIL_DESC depth{CD3D11_DEFAULT{}}; depth.DepthEnable = FALSE;
    CD3D11_RASTERIZER_DESC sides{CD3D11_DEFAULT{}}; sides.CullMode = D3D11_CULL_NONE;
    if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &brightest_);
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilState(&depth, &noDepth_);
    if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&sides, &bothSides_);
    constexpr D3D11_QUERY_DESC query{D3D11_QUERY_OCCLUSION, 0};
    for (auto& c : counts_) if (SUCCEEDED(hr)) hr = device->CreateQuery(&query, &c.query);
    return SUCCEEDED(hr) || Fail("the flames could not be set up");
}

void Flames::Draw(ID3D11DeviceContext* context, const RayTracer::Call& call, bool adds) {
    // Where no wet ground was in view for a while, now and then is enough to notice when there is some again.
    if (broken_ || draws_ >= kDraws || (idle_ > kPatience && frame_ % 4)) return;
    if (!adds) {
        ComPtr<ID3D11Buffer> shape; UINT stride = 0, offset = 0; D3D11_BUFFER_DESC desc{}; context->IAGetVertexBuffers(0, 1, &shape, &stride, &offset);
        if (shape) shape->GetDesc(&desc);
        if (desc.Usage != D3D11_USAGE_DYNAMIC) return;
    }
    D3D11_PRIMITIVE_TOPOLOGY topology{}; context->IAGetPrimitiveTopology(&topology);
    UINT64 corners = 0;
    if (topology == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST) corners = call.count / 3 * 3;
    else if (topology == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP && call.count > 2) corners = (call.count - 2) * 3ull;
    corners *= std::max(call.instances, 1u);
    if (!corners || corners > kLargest || corners_ + corners > kCorners || !Setup(context)) return;
    ComPtr<ID3D11VertexShader> vertex; ComPtr<ID3D11PixelShader> pixel; ComPtr<ID3D11GeometryShader> other, writer; ComPtr<ID3D11HullShader> hull;
    context->VSGetShader(&vertex, nullptr, nullptr); context->PSGetShader(&pixel, nullptr, nullptr); context->GSGetShader(&other, nullptr, nullptr); context->HSGetShader(&hull, nullptr, nullptr);
    if (!vertex || !pixel || other || hull) return;
    ID3D11RenderTargetView* before[8]{}; ComPtr<ID3D11DepthStencilView> depth; context->OMGetRenderTargets(8, before, &depth);
    const auto done = [&] { for (auto* view : before) if (view) view->Release(); };
    ComPtr<ID3D11Resource> resource; ComPtr<ID3D11Texture2D> scene; D3D11_TEXTURE2D_DESC size{};
    if (before[0]) { before[0]->GetResource(&resource); if (SUCCEEDED(resource.As(&scene))) scene->GetDesc(&size); }
    if (!depth || !size.Width || size.SampleDesc.Count != 1 || size.ArraySize != 1 || before[1]) return done();
    if (size.Width != size_.Width || size.Height != size_.Height || size.Format != size_.Format) {
        light_.Reset(); lightWrite_.Reset(); lightView_.Reset(); corners_ = draws_ = 0; size_ = size;
        const CD3D11_TEXTURE2D_DESC image(size.Format, size.Width, size.Height, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
        if (FAILED(device_->CreateTexture2D(&image, nullptr, &light_)) || FAILED(device_->CreateRenderTargetView(light_.Get(), nullptr, &lightWrite_)) ||
            FAILED(device_->CreateShaderResourceView(light_.Get(), nullptr, &lightView_))) { Fail("the image for the flames could not be created"); return done(); }
    }
    if (writersAt_ != frame_) { writersAt_ = frame_; writers_ = 0; }
    if (!RayTracer::Writer(device_, vertex.Get(), writer, writers_)) return done();

    if (!corners_) { constexpr float black[4]{}; context->ClearRenderTargetView(lightWrite_.Get(), black); }
    context->OMSetRenderTargets(1, lightWrite_.GetAddressOf(), depth.Get());
    call.Repeat(context);
    const UINT at = corners_ * 16, zero = 0; ID3D11Buffer *into = list_.Get(), *none = nullptr;
    context->PSSetShader(nullptr, nullptr, 0); context->GSSetShader(writer.Get(), nullptr, 0); context->SOSetTargets(1, &into, &at);
    call.Repeat(context);
    context->SOSetTargets(1, &none, &zero); context->GSSetShader(nullptr, nullptr, 0); context->PSSetShader(pixel.Get(), nullptr, 0);
    context->OMSetRenderTargets(8, before, depth.Get());
    corners_ += static_cast<UINT>(corners); ++draws_;
    done();
}

bool Flames::Mirror(ID3D11DeviceContext* context, ID3D11ShaderResourceView* cameras, ID3D11ShaderResourceView* wet, ID3D11RenderTargetView* to, const float (&part)[2], const UINT (&size)[2], UINT scale) {
    for (auto& c : counts_) {
        UINT64 pixels = 0;
        if (!c.waiting || context->GetData(c.query.Get(), &pixels, sizeof pixels, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
        c.waiting = false; idle_ = pixels ? 0 : idle_ + 1;
    }
    if (broken_ || !corners_) return false;
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(context->Map(settings_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) return false;
    const Settings settings{{part[0], part[1]}, {size[0], size[1]}, scale, {}};
    std::memcpy(map.pData, &settings, sizeof settings); context->Unmap(settings_.Get(), 0);

    const KeptState game(context);
    constexpr float nothing[4]{}; context->ClearRenderTargetView(to, nothing);
    const D3D11_VIEWPORT view{0, 0, static_cast<float>((size[0] + scale - 1) / scale), static_cast<float>((size[1] + scale - 1) / scale), 0, 1};
    ID3D11ShaderResourceView *places[2] = {cameras, listView_.Get()}, *images[2] = {wet, lightView_.Get()};
    context->OMSetRenderTargets(1, &to, nullptr); context->OMSetBlendState(brightest_.Get(), nullptr, ~0u); context->OMSetDepthStencilState(noDepth_.Get(), 0);
    context->RSSetState(bothSides_.Get()); context->RSSetViewports(1, &view);
    context->IASetInputLayout(nullptr); context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->HSSetShader(nullptr, nullptr, 0); context->GSSetShader(nullptr, nullptr, 0);
    context->VSSetShader(vertex_.Get(), nullptr, 0); context->VSSetShaderResources(0, 2, places);
    context->PSSetShader(pixel_.Get(), nullptr, 0); context->PSSetShaderResources(0, 2, images); context->PSSetConstantBuffers(0, 1, settings_.GetAddressOf());
    const auto free = std::find_if(counts_.begin(), counts_.end(), [](const Count& c) { return !c.waiting; });
    if (free != counts_.end()) context->Begin(free->query.Get());
    context->Draw(corners_, 0);
    if (free != counts_.end()) { context->End(free->query.Get()); free->waiting = true; }
    return true;
}
}
