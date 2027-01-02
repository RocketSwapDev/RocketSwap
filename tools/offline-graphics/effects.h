#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <string>

#include "flames.h"
#include "fsr.h"
#include "raytrace.h"
#include "surface.h"

namespace offline {
using Microsoft::WRL::ComPtr;

// What the player picked in RocketSwap. Every strength goes from 0 to 2, 1 is normal.
struct Options {
    bool enabled = true;
    int upscale = 0;  // 1: the game draws smaller and the picture is upscaled, 2: with FSR 3. How much smaller is the game's own setting.
    int key = VK_F10;  // compares with and without the effects, and saves a capture together with Ctrl
    int quality = 1;  // 0 Balanced, 1 High, 2 Ultra, 3 Ray Tracing, 4 Ray Tracing Max
    float light = 1.0f, shade = 1.0f, reflections = 1.0f, haze = 1.0f, beams = 1.0f, glow = 1.0f;
    float grade = 1.0f, sharpness = 0.5f, saturation = 1.18f, contrast = 1.25f, exposure = 1.0f;
};

// Where the game's camera is inside its constant buffer.
struct CameraSource {
    bool known = false;
    UINT at = 0;         // byte offset of the view projection matrix
    bool flipped = false;
    UINT position = 0;   // 1: minus the vector at +80, 2: the vector at +64
    bool mirrored = false;
    float tanX = 1.0f, tanY = 0.5625f, scale = 1.0f, offset = -10.0f;  // used until it is known
};

// How the game drew this picture. It can be smaller than the window and moved by a part of a pixel.
struct Drawing {
    UINT width = 0, height = 0;          // the part of the game's depth and light images that was used, 0 for all
    float moveX = 0.0f, moveY = 0.0f;    // in pixels
    ID3D11Texture2D* window = nullptr;   // where the upscaled picture goes, or null when nothing is upscaled
};

// Finds the matrix and proves it: only a real camera passes every check.
bool FindCamera(const float* data, size_t floats, float aspect, CameraSource& found);

class Effects {
public:
    // sceneLight: the game's light values from before its film look, or null when it isn't known.
    bool Render(ID3D11DeviceContext* context, ID3D11Texture2D* picture, ID3D11Texture2D* depth, ID3D11Texture2D* sceneLight,
                ID3D11Buffer* camera, const CameraSource& source, const Options& options, RayTracer* tracer = nullptr, const Drawing& drawing = {}, const Surfaces::Images* surfaces = nullptr, Flames* flames = nullptr);
    void Forget() { reset_ = true; }
    const std::string& Error() const { return error_; }
    const std::string& FsrError() const { return fsr_.Error(); }    // empty while FSR 3 works
    float Milliseconds() const { return milliseconds_; }
    ID3D11Texture2D* PictureBefore() const { return before_.Get(); }
    ID3D11Texture2D* LightImage() const { return lightCopy_.Get(); }
    ID3D11Texture2D* DistanceImage() const { return distance_.texture.Get(); }
    ID3D11Texture2D* MovingImage() const { return moves_.texture.Get(); }
    ID3D11Texture2D* ShineImage() const { return shine_.texture.Get(); }
    ID3D11Texture2D* FakeImage() const { return fake_.texture.Get(); }
    ID3D11Texture2D* MirrorImage() const { return cleanMirror_.texture.Get(); }

private:
    struct Image {
        ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11ShaderResourceView> view; ComPtr<ID3D11UnorderedAccessView> write;
        UINT width = 0, height = 0;
    };
    struct List { ComPtr<ID3D11Buffer> buffer; ComPtr<ID3D11ShaderResourceView> view; ComPtr<ID3D11UnorderedAccessView> write; };
    bool Setup(ID3D11Device* device);
    bool Resize(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& picture, const D3D11_TEXTURE2D_DESC& depth, UINT scale);
    bool ResizeWindow(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& window);
    bool CopyLight(ID3D11DeviceContext* context, ID3D11Texture2D* light, const D3D11_TEXTURE2D_DESC& picture);
    bool Make(ID3D11Device* device, Image& image, UINT width, UINT height, DXGI_FORMAT format);
    bool Make(ID3D11Device* device, List& list, UINT stride, UINT count);
    void Run(ID3D11DeviceContext* context, int shader, UINT width, UINT height,
             std::initializer_list<ID3D11ShaderResourceView*> in, std::initializer_list<ID3D11UnorderedAccessView*> out);
    bool Fail(const char* what, HRESULT code);

    ComPtr<ID3D11Device> device_;
    std::array<ComPtr<ID3D11ComputeShader>, 32> shaders_;
    ComPtr<ID3D11Buffer> constants_;
    ComPtr<ID3D11SamplerState> linear_, point_;
    ComPtr<ID3D11Texture2D> before_, depthCopy_, lightCopy_, result_;
    ComPtr<ID3D11ShaderResourceView> beforeView_, resultView_, depthView_, lightView_, cameraView_;
    ComPtr<ID3D11UnorderedAccessView> resultWrite_, windowWrite_;
    Fsr fsr_; Image motion_; bool noFsr_ = false;
    ComPtr<ID3D11Texture2D> window_; Image big_[2]; D3D11_TEXTURE2D_DESC windowDesc_{}; bool bigReset_ = true;
    ComPtr<ID3D11Buffer> cameraBuffer_;
    ComPtr<ID3D11RenderTargetView> movesTarget_, flamesTarget_;
    Image moves_, flames_, distance_, halfDistance_[2], halfColor_, normal_, rays_, mirrorRays_, merged_, light_[2], mirror_[2], age_[2], mirrorAge_[2], shine_, fake_, polish_, reach_;
    Image clean_[2], cleanMirror_, memory_[2], glowDown_[6], glowUp_[6], averageDown_[5], average_, beams_, small_;
    List cameras_[2], mood_[2], match_[2];
    UINT scale_ = 0;
    D3D11_TEXTURE2D_DESC pictureDesc_{}, depthDesc_{};
    uint32_t constant_[44]{};
    uint64_t frame_ = 0;
    bool reset_ = true;
    std::string error_;
    struct Timer { ComPtr<ID3D11Query> disjoint, start, end; bool waiting = false; };
    std::array<Timer, 4> timers_;
    float milliseconds_ = 0.0f;
};
}
