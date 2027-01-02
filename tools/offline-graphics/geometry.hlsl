// Turns the corners the game's own shaders put on the screen back into places in the arena, for ray tracing.
struct Camera { float3 right; float tanX; float3 up; float tanY; float3 forward; float scale; float3 position; float offset; };
StructuredBuffer<Camera> Cam : register(t0);
Buffer<float4> OnScreen : register(t1);
RWTexture2D<float4> Corners : register(u0);
RWBuffer<float4> Checks : register(u0);
cbuffer Range : register(b0) { uint First; uint Count; uint2 Unused; };

float3 InArena(float4 p) {
    const Camera c = Cam[0];
    return c.forward * p.w + c.right * (p.x * c.tanX) + c.up * (p.y * c.tanY) + c.position;
}

[numthreads(64, 1, 1)]
void PlaceCorners(uint id : SV_DispatchThreadID) {
    if (id >= Count) return;
    const uint i = First + id;
    Corners[uint2(i % 4096, i / 4096)] = float4(InArena(OnScreen[i]), 1);
}
[numthreads(64, 1, 1)]
void PlaceChecks(uint id : SV_DispatchThreadID) { if (id < Count) Checks[id] = float4(InArena(OnScreen[id]), 1); }

[numthreads(1, 1, 1)]
void ShareCamera() {
    for (uint i = 0; i < 2; ++i) {
        const Camera c = Cam[i];
        Corners[uint2(i * 4, 0)] = float4(c.right, c.tanX); Corners[uint2(i * 4 + 1, 0)] = float4(c.up, c.tanY);
        Corners[uint2(i * 4 + 2, 0)] = float4(c.forward, c.scale); Corners[uint2(i * 4 + 3, 0)] = float4(c.position, c.offset);
    }
}
