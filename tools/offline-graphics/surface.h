#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "raytrace.h"

namespace offline {
using Microsoft::WRL::ComPtr;

// What the things in the arena are made of, as the game's own materials say it. Its shaders also work out where a surface faces
// and how shiny it is, but the game only keeps the color. Here the rest is kept too. Paint, glass and wet ground show a reflection
// image of the game's. They are drawn twice more, with a gray and with a black image instead: the difference is how much they reflect.
// Tires and other dull things have no such image, so they never reflect.
class Surfaces {
public:
    // What the effects read afterwards, in the size of the game's scene.
    struct Images { ID3D11ShaderResourceView *facing, *gray, *black, *gloss, *plain; };
    // What a pixel shader gives. images: how many it writes. clear: it writes nothing where the reflection is kept. cubes: where it reads reflection images.
    struct Kind { uint8_t images = 0, clear = 0, count = 0, cubes[2]{}; };

    static Kind Read(const void* code, size_t size);
    // Looks at the game's pixel shaders when it creates them.
    static void Remember(ID3D11DeviceChild* shader, const void* code, SIZE_T size);

    void Begin() { used_ = false; pixel_ = nullptr; blend_ = nullptr; depthState_ = nullptr; copies_ = 0; drawn_ = lost_[0] = lost_[1] = lost_[2] = 0; }     // a new picture
    void Targets() { tied_ = again_ = glows_ = false; scene_.Reset(); depth_.Reset(); }                           // the game draws into something else now
    void Leave(ID3D11DeviceContext* context);                           // the same, while the picture is still being drawn
    void Before(ID3D11DeviceContext* context);                          // before every draw of the scene
    bool Again() const { return again_; }
    bool Glows() { const bool is = glows_; glows_ = false; return is; } // whether the draw was something see-through, like flames (see flames.h)
    bool Adds() const { return adds_; }                                 // and whether it only adds light
    void After(ID3D11DeviceContext* context, const RayTracer::Call& call);
    void Untie(ID3D11DeviceContext* context);
    bool Finish(ID3D11DeviceContext* context, UINT width, UINT height, Images& images);      // false: nothing is known about this picture
    const std::string& Error() const { return error_; }
    std::array<std::pair<const wchar_t*, ID3D11Texture2D*>, 5> All() const {       // for captures
        return {{{L"facing.raw", facing_.texture.Get()}, {L"gray.raw", gray_.texture.Get()}, {L"black.raw", black_.texture.Get()}, {L"gloss.raw", gloss_.texture.Get()}, {L"plain.raw", plain_.texture.Get()}}};
    }
    UINT Measured() const { return counting_; }
    std::string Report() const { return std::to_string(drawn_) + " draws, direction lost in " + std::to_string(lost_[0]) + ", reflection in " + std::to_string(lost_[1]) + ", gloss in " + std::to_string(lost_[2]); }

private:
    struct Target { ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11RenderTargetView> write; ComPtr<ID3D11ShaderResourceView> view; };
    bool Tie(ID3D11DeviceContext* context);
    bool Setup(ID3D11DeviceContext* context, const D3D11_TEXTURE2D_DESC& scene);
    void Copy(ID3D11DeviceContext* context);

    std::string error_;
    bool tied_ = false, again_ = false, glows_ = false, adds_ = false, used_ = false, changed_ = false, broken_ = false;
    enum class Mix : uint8_t { Nothing, Solid, Blended } mix_ = Mix::Solid;     // how the game mixes the draw with what is there
    Kind kind_; UINT copies_ = 0, counting_ = 0, order_ = 0; bool deep_ = false, writes_ = false, bare_ = false, cover_ = false;
    UINT drawn_ = 0, lost_[3]{}; bool loses_[3]{};                      // for captures: in how many draws the game's blending keeps our images empty
    ID3D11PixelShader* pixel_ = nullptr; ID3D11BlendState* blend_ = nullptr; ID3D11DepthStencilState* depthState_ = nullptr;      // only compared, within one picture
    ComPtr<ID3D11RenderTargetView> scene_; ComPtr<ID3D11DepthStencilView> depth_;
    ID3D11Device* device_ = nullptr; D3D11_TEXTURE2D_DESC size_{};
    Target facing_, gray_, black_, gloss_, plain_;
    ComPtr<ID3D11ShaderResourceView> grayCube_, blackCube_;
    ComPtr<ID3D11DepthStencilState> same_[3];                           // the same depth again: nearer or equal, farther or equal, equal
    ComPtr<ID3D11PixelShader> nothing_;
};
}
