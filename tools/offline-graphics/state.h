#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>

namespace offline {
using Microsoft::WRL::ComPtr;
// Everything the game set up for drawing that our own draws change. It comes back when this goes away.
class KeptState {
public:
    explicit KeptState(ID3D11DeviceContext* context) : context_(context) {
        context->IAGetInputLayout(&input_); context->IAGetPrimitiveTopology(&topology_);
        context->VSGetShader(&vertex_, nullptr, nullptr); context->PSGetShader(&pixel_, nullptr, nullptr); context->GSGetShader(&geometry_, nullptr, nullptr); context->HSGetShader(&hull_, nullptr, nullptr);
        context->VSGetConstantBuffers(0, 1, &vertexConstants_); context->PSGetConstantBuffers(0, 1, &pixelConstants_);
        context->VSGetShaderResources(0, kViews, vertexViews_); context->PSGetShaderResources(0, kViews, pixelViews_);
        context->RSGetState(&raster_); context->RSGetViewports(&viewCount_, views_);
        context->OMGetDepthStencilState(&depth_, &reference_); context->OMGetBlendState(&blend_, factor_, &mask_); context->OMGetRenderTargets(8, targets_, &target_);
    }
    ~KeptState() {
        context_->OMSetRenderTargets(8, targets_, target_.Get()); context_->OMSetBlendState(blend_.Get(), factor_, mask_); context_->OMSetDepthStencilState(depth_.Get(), reference_);
        context_->RSSetState(raster_.Get()); context_->RSSetViewports(viewCount_, views_); context_->IASetInputLayout(input_.Get()); context_->IASetPrimitiveTopology(topology_);
        context_->HSSetShader(hull_.Get(), nullptr, 0); context_->GSSetShader(geometry_.Get(), nullptr, 0); context_->VSSetShader(vertex_.Get(), nullptr, 0); context_->PSSetShader(pixel_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, vertexConstants_.GetAddressOf()); context_->PSSetConstantBuffers(0, 1, pixelConstants_.GetAddressOf());
        context_->VSSetShaderResources(0, kViews, vertexViews_); context_->PSSetShaderResources(0, kViews, pixelViews_);
        for (auto* v : vertexViews_) if (v) v->Release();
        for (auto* v : pixelViews_) if (v) v->Release();
        for (auto* t : targets_) if (t) t->Release();
    }
    KeptState(const KeptState&) = delete; KeptState& operator=(const KeptState&) = delete;

private:
    static constexpr UINT kViews = 4;
    ID3D11DeviceContext* context_;
    ComPtr<ID3D11InputLayout> input_; D3D11_PRIMITIVE_TOPOLOGY topology_{};
    ComPtr<ID3D11VertexShader> vertex_; ComPtr<ID3D11PixelShader> pixel_; ComPtr<ID3D11GeometryShader> geometry_; ComPtr<ID3D11HullShader> hull_;
    ComPtr<ID3D11Buffer> vertexConstants_, pixelConstants_; ID3D11ShaderResourceView *vertexViews_[kViews]{}, *pixelViews_[kViews]{};
    ComPtr<ID3D11RasterizerState> raster_; ComPtr<ID3D11DepthStencilState> depth_; ComPtr<ID3D11BlendState> blend_;
    ID3D11RenderTargetView* targets_[8]{}; ComPtr<ID3D11DepthStencilView> target_;
    D3D11_VIEWPORT views_[16]{}; UINT viewCount_ = 16, reference_ = 0, mask_ = 0; float factor_[4]{};
};
}
