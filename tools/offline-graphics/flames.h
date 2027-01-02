#pragma once
#include <array>
#include <string>
#include <utility>

#include "raytrace.h"

namespace offline {
// Boost, sparks, smoke and glowing things in wet ground. They are see-through, so neither the distances in the picture nor the traced
// shapes know them. That's why they are kept here while the game draws them. Flames and sparks only add light, and smoke is made anew
// for every picture. Glass and nets are neither.
// 1. every draw runs again into a black image of ours, which then holds only their light,
// 2. and once more to write down where its corners are,
// 3. after the scene those corners are flipped below the ground and show the light from 1. Only wet ground shows them.
class Flames {
public:
    void Begin() { corners_ = draws_ = 0; ++frame_; }                   // a new picture
    // After one of the game's see-through draws, with everything still set up for it.
    void Draw(ID3D11DeviceContext* context, const RayTracer::Call& call, bool adds);
    // part: how much of the game's image belongs to the picture. size: the picture. wet: 1 on wet ground, in the size of the picture.
    // to: every scale-th pixel. rgb: light, a: how far away it is. False: there is nothing to show.
    bool Mirror(ID3D11DeviceContext* context, ID3D11ShaderResourceView* cameras, ID3D11ShaderResourceView* wet, ID3D11RenderTargetView* to, const float (&part)[2], const UINT (&size)[2], UINT scale);
    ID3D11Texture2D* Image() const { return corners_ ? light_.Get() : nullptr; }       // for captures
    std::string Report() const { return std::to_string(draws_) + " draws with " + std::to_string(corners_ / 3) + " triangles" + (idle_ > kPatience ? ", no wet ground" : ""); }
    const std::string& Error() const { return error_; }

private:
    static constexpr UINT kCorners = 240000, kLargest = 12000, kDraws = 300, kPatience = 60;
    bool Setup(ID3D11DeviceContext* context);
    bool Fail(const char* what) { error_ = what; broken_ = true; return false; }

    std::string error_; bool broken_ = false;
    UINT corners_ = 0, draws_ = 0, writers_ = 0, idle_ = 0; uint64_t frame_ = 0, writersAt_ = 0;
    ID3D11Device* device_ = nullptr; D3D11_TEXTURE2D_DESC size_{};
    ComPtr<ID3D11Texture2D> light_; ComPtr<ID3D11RenderTargetView> lightWrite_; ComPtr<ID3D11ShaderResourceView> lightView_;
    ComPtr<ID3D11Buffer> list_, settings_; ComPtr<ID3D11ShaderResourceView> listView_;
    ComPtr<ID3D11VertexShader> vertex_; ComPtr<ID3D11PixelShader> pixel_; ComPtr<ID3D11BlendState> brightest_; ComPtr<ID3D11DepthStencilState> noDepth_; ComPtr<ID3D11RasterizerState> bothSides_;
    struct Count { ComPtr<ID3D11Query> query; bool waiting = false; };
    std::array<Count, 4> counts_;                                       // how many pixels showed something, a few pictures later
};
}
