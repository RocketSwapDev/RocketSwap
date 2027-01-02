#pragma once
#include <d3d11_4.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <string>
#include <map>
#include <unordered_map>
#include <vector>

namespace offline {
using Microsoft::WRL::ComPtr;

// Real ray tracing for UE3 Ray Marched. The game can't do it, so a second graphics device traces the rays:
// 1. while the game draws, its vertex shaders run once more and write down where every corner of a shape is,
// 2. shapes that stay in place are kept, also when they leave the picture; cars and the ball are new in every frame,
// 3. the second device traces rays through all of them and hands the light back.
class RayTracer {
public:
    struct Call {
        UINT count, instances, start; INT base; UINT firstInstance; bool indexed;
        void Repeat(ID3D11DeviceContext* context) const {                // the same draw again
            if (indexed) { if (instances) context->DrawIndexedInstanced(count, instances, start, base, firstInstance); else context->DrawIndexed(count, start, base); }
            else if (instances) context->DrawInstanced(count, instances, start, firstInstance); else context->Draw(count, start);
        }
    };
    struct Images { ID3D11Texture2D *distance, *normal, *color, *remembered, *polish; };

    // Keeps the code of the game's vertex shaders when it creates them.
    static void Remember(ID3D11DeviceChild* shader, const void* code, SIZE_T size);
    // The shader that writes down where the corners of such a shader are. made: how many were new in this picture.
    static bool Writer(ID3D11Device* device, ID3D11VertexShader* vertex, ComPtr<ID3D11GeometryShader>& writer, UINT& made);
    // Whether this graphics card can do it. The reason is for the log and the player.
    static bool Supported(IDXGIAdapter* adapter, std::string& why);

    ~RayTracer() { Stop(); }
    // rays: false only watches what moves, which also works without ray tracing.
    bool Start(ID3D11DeviceContext* context, bool rays, std::string& why);
    void Stop();
    bool Ready() const { return ready_; }
    bool Rays() const { return ready_ && tracing_; }
    const std::string& Error() const { return error_; }

    // Before each of the game's draws of its scene, with everything still set up for it.
    void Draw(const Call& call);
    // After the scene. Uses the camera the effects found. False: ray tracing stopped for good.
    bool Trace(ID3D11ShaderResourceView* cameras, const Images& images, UINT width, UINT height, UINT every, UINT fullWidth, UINT fullHeight, UINT rays, bool mirrored, bool reset);
    // Draws where moving things were in the last picture. Call it before Trace or FinishPicture, they end the picture.
    void DrawMoves(ID3D11RenderTargetView* to, ID3D11ShaderResourceView* distance, const D3D11_VIEWPORT& view);
    void FinishPicture(ID3D11ShaderResourceView* cameras);   // the end of a picture without rays
    ID3D11ShaderResourceView* Light() const { return light_.view.Get(); }
    ID3D11ShaderResourceView* Mirror() const { return mirror_.view.Get(); }
    ID3D11ShaderResourceView* Reach() const { return reach_.view.Get(); }
    float Milliseconds() const { return milliseconds_; }
    void Forget();                       // another arena: throw the kept shapes away
    void Skip();                         // this picture got no rays: throw away what was collected for it
    std::string Report() const;

private:
    static constexpr UINT kFrames = 3, kChecks = 1536, kCheckRows = kChecks * 3 + 4, kRow = 4096;      // the last four rows: the camera
    static constexpr UINT kFreshCorners = kRow * 960, kMovingCorners = 1500000, kPoolCorners = 11000000, kCells = 1u << 21;
    struct Shared { ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11ShaderResourceView> view; ComPtr<ID3D11UnorderedAccessView> write; ComPtr<ID3D12Resource> other; };
    // steady: how often it was still there. good and bad: how often the picture showed it, and how often it wasn't there.
    enum class Group : UINT { Unknown = 4, Solid = 1, Thin = 2, Moving = 8 };
    struct Kept { float corner[9]; UINT at; D3D12_GPU_VIRTUAL_ADDRESS shape; UINT64 room; bool seen; UINT steady, number; uint64_t since; float good, bad; Group group; };
    struct Mesh {
        UINT corners = 0, id = 0, waiting = 0, moves = 0, sides = 0, copies = 0, pictures = 0; bool moving = false, wanted = true, tooBig = false;
        UINT drove = 0, still = 0;                                       // for moving things: how often they really did, and since when they don't
        uint64_t last = 0; std::vector<Kept> kept; std::vector<std::array<float, 9>> spots;     // spots: where moving ones were at the last look
    };
    struct Check { uint64_t mesh; UINT at; };                            // at: where its corners wait in the pool, or kNone
    struct CheckList { ComPtr<ID3D11Buffer> staging; std::vector<Check> checks; bool waiting = false; };
    struct Move { UINT from, to, count; };
    struct Mover { uint64_t mesh; UINT at, count; };
    struct Build { uint64_t mesh; UINT at; };
    struct Block { ComPtr<ID3D12Resource> buffer; UINT64 size = 0, used = 0; };
    struct Spare { D3D12_GPU_VIRTUAL_ADDRESS at; uint64_t since; };      // room of a shape that is gone
    static constexpr UINT kNone = 0xffffffff;

    bool Fail(const char* what, HRESULT code = S_OK);
    bool Make(Shared& image, UINT width, UINT height, DXGI_FORMAT format);
    ComPtr<ID3D12Resource> Buffer(UINT64 size, D3D12_HEAP_TYPE heap, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state);
    bool Resize(UINT width, UINT height);
    void Capture(const Call& call, ID3D11GeometryShader* writer, UINT fresh, UINT check);
    bool StartShapes(std::string& why);
    void ReadChecks();
    void Place(ID3D11ShaderResourceView* cameras);
    void EndPicture();
    void Judge(const UINT* votes);
    void Drop(Mesh& mesh, size_t at);
    UINT Take(UINT corners);
    void Give(UINT at, UINT corners);
    D3D12_GPU_VIRTUAL_ADDRESS Shape(ID3D12GraphicsCommandList4* list, UINT at, UINT corners, Block* fixed, UINT64& scratchUsed, UINT64* room = nullptr);
    bool WaitFor(UINT64 value);

    bool ready_ = false, tracing_ = false;
    std::string error_;
    // the game's device
    ID3D11DeviceContext* context_ = nullptr;
    ComPtr<ID3D11Device5> device_; ComPtr<ID3D11DeviceContext4> context4_;
    ComPtr<ID3D11Fence> fence_;
    ComPtr<ID3D11Buffer> fresh_, before_, checksOnScreen_, checksPlaced_, range_;
    ComPtr<ID3D11ShaderResourceView> freshView_, beforeView_, checksView_; ComPtr<ID3D11UnorderedAccessView> checksWrite_;
    ComPtr<ID3D11ComputeShader> placeCorners_, placeChecks_, shareCamera_;
    ComPtr<ID3D11VertexShader> moveVertex_; ComPtr<ID3D11PixelShader> movePixel_; ComPtr<ID3D11RasterizerState> bothSides_; ComPtr<ID3D11DepthStencilState> noDepth_;
    Shared corners_, camera_, distance_, normal_, color_, oldDistance_, oldNormal_, oldColor_, light_, mirror_, polish_, reach_;
    std::array<CheckList, 8> lists_; CheckList* list_ = nullptr;
    UINT freshLow_ = 0, freshHigh_ = kFreshCorners, newWriters_ = 0;
    std::vector<Mover> movers_; std::unordered_map<uint64_t, UINT> moversBefore_;
    std::vector<Move> moves_; std::vector<Build> builds_;
    std::unordered_map<uint64_t, Mesh> meshes_; UINT nextId_ = 0;
    std::vector<std::pair<UINT, UINT>> free_;                            // places in the pool: at, size
    std::vector<UINT> numbers_; UINT nextNumber_ = 1;                    // free numbers of shapes, 0 is everything that moves
    uint64_t frame_ = 0; uint64_t forgot_ = 0; UINT strange_ = 0, wrong_ = 0, seen_ = 0, unknown_ = 0, width_ = 0, height_ = 0, keptCount_ = 0, movingCorners_ = 0, skipped_ = 0;
    bool resetMemory_ = true;
    // the device that traces
    ComPtr<ID3D12Device5> tracer_; ComPtr<ID3D12CommandQueue> queue_; ComPtr<ID3D12Fence> fence12_; UINT64 value_ = 0;
    std::array<ComPtr<ID3D12CommandAllocator>, kFrames> allocators_; std::array<UINT64, kFrames> used_{};
    ComPtr<ID3D12GraphicsCommandList4> commands_;
    ComPtr<ID3D12RootSignature> layout_; std::array<ComPtr<ID3D12PipelineState>, 6> steps_;
    ComPtr<ID3D12DescriptorHeap> views_;
    ComPtr<ID3D12Resource> pool_, cells_, mean_, scratch_, scene_, settings_, instances_, votes_, noVotes_, votesBack_;
    Block movingShape_; std::vector<Block> shapes_; std::multimap<UINT64, Spare> spare_;
    ComPtr<ID3D12QueryHeap> clock_; ComPtr<ID3D12Resource> times_; UINT64 ticks_ = 1; float milliseconds_ = 0;
    HANDLE event_ = nullptr;
};
}
