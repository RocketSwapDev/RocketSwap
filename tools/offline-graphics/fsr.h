#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <initializer_list>
#include <string>

namespace offline {
using Microsoft::WRL::ComPtr;

// AMD FidelityFX Super Resolution 3, its upscaler only. AMD's shaders are in fsr/amd (MIT license), this runs them on the
// game's own Direct3D 11 device, so it works on graphics cards of every brand.
class Fsr {
public:
    struct Picture {
        ID3D11ShaderResourceView* color = nullptr;      // the finished small picture, in display colors
        ID3D11ShaderResourceView* distance = nullptr;   // how far away every pixel is, in the game's units
        ID3D11ShaderResourceView* motion = nullptr;     // where every pixel was in the last picture, minus where it is now
        UINT width = 0, height = 0, outWidth = 0, outHeight = 0;
        float moveX = 0, moveY = 0;                     // the part of a pixel this picture is moved by
        float tanX = 1, tanY = 1;
        float sharpness = 1;                            // 0 none, 1 as sharp as AMD allows
        bool reset = false;                             // nothing from the last picture can be used
    };
    // Changes the compute shader and what is bound to it. The caller puts the game's own things back.
    bool Run(ID3D11DeviceContext* context, const Picture& picture, ID3D11UnorderedAccessView* window);
    void Release();
    const std::string& Error() const { return error_; }
    static constexpr UINT kWrites = 5;                  // how many images one pass writes

private:
    struct Image { ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11ShaderResourceView> view; ComPtr<ID3D11UnorderedAccessView> write[3]; };
    bool Setup(ID3D11Device* device, const Picture& picture);
    bool Make(ID3D11Device* device, Image& image, UINT width, UINT height, DXGI_FORMAT format, UINT levels = 1);
    void Pass(ID3D11DeviceContext* context, int shader, UINT width, UINT height, UINT group, std::initializer_list<ID3D11ShaderResourceView*> in, std::initializer_list<ID3D11UnorderedAccessView*> out);

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11ComputeShader> shaders_[8];
    ComPtr<ID3D11Buffer> constants_; ComPtr<ID3D11SamplerState> linear_;
    Image motion_, depth_, before_, farthest_, farthestHalf_, changes_, shading_, masks_, locks_, instability_;
    Image luma_[2], known_[2], lumaHistory_[2], history_[2];
    UINT width_ = 0, height_ = 0, outWidth_ = 0, outHeight_ = 0, frame_ = 0;    // frame_: pictures since the last reset
    float lastX_ = 0, lastY_ = 0; bool turn_ = false;
    std::string error_;
};
}
