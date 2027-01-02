// Turns the corners the game's own shaders put on the screen back into places in the arena, for ray tracing.
struct Camera { float3 right; float tanX; float3 up; float tanY; float3 forward; float scale; float3 position; float offset; float2 shift; float2 unused; };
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
void PlaceChecks(uint id : SV_DispatchThreadID) {
    if (id < Count) { Checks[id] = float4(InArena(OnScreen[id]), 1); return; }
    // behind them the camera, so it's known later what was in view
    const Camera c = Cam[0];
    const float4 rows[4] = {float4(c.right / c.tanX, c.shift.x), float4(c.up / c.tanY, c.shift.y), float4(c.forward, 0), float4(c.position, 0)};
    if (id < Count + 4) Checks[id] = rows[id - Count];
}

[numthreads(1, 1, 1)]
void ShareCamera() {
    for (uint i = 0; i < 2; ++i) {
        const Camera c = Cam[i];
        Corners[uint2(i * 5, 0)] = float4(c.right, c.tanX); Corners[uint2(i * 5 + 1, 0)] = float4(c.up, c.tanY);
        Corners[uint2(i * 5 + 2, 0)] = float4(c.forward, c.scale); Corners[uint2(i * 5 + 3, 0)] = float4(c.position, c.offset);
        Corners[uint2(i * 5 + 4, 0)] = float4(c.shift, 0, 0);
    }
}

// For things that hide what was there before, but tell nothing about reflection and gloss themselves (see surface.cpp).
struct Two { float4 reflection : SV_Target0; float4 gloss : SV_Target1; };
Two Nothing() { Two o; o.reflection = 0; o.gloss = float4(0, 0, 0, 1); return o; }

// Draws everything that moves once more and notes where it was in the last picture.
Buffer<float4> Before : register(t2);
Texture2D<float> Distance : register(t3);
struct Move { float4 at : SV_Position; float4 now : NOW; float4 was : WAS; };
Move MoveVs(uint id : SV_VertexID) { Move o; o.at = o.now = OnScreen[First + id]; o.was = Before[Unused.x + id]; return o; }
float4 MovePs(Move m) : SV_Target {
    const float z = Distance[uint2(m.at.xy)];
    if (abs(m.now.w - z) > 0.01 * z + 2.0 || m.was.w < 1.0) discard;          // something else is in front of it
    return float4(m.was.xy / m.was.w * float2(0.5, -0.5) + 0.5, m.was.w, 1);
}

// Flames and other see-through things in wet ground (see flames.h). Every triangle is flipped below the ground, and shows the light
// that was there in the picture.
struct Flame { float4 at : SV_Position; float4 now : NOW; float4 place : PLACE; nointerpolation float eye : EYE; };
Flame FlameVs(uint id : SV_VertexID) {
    Flame o = (Flame)0;
    const Camera c = Cam[0];
    const uint first = id / 3 * 3;
    float3 corner[3];
    [unroll] for (uint i = 0; i < 3; ++i) corner[i] = InArena(OnScreen[first + i]);
    const float longest = max(distance(corner[0], corner[1]), max(distance(corner[1], corner[2]), distance(corner[2], corner[0])));
    const float low = min(corner[0].z, min(corner[1].z, corner[2].z)), high = max(corner[0].z, max(corner[1].z, corner[2].z));
    if (longest > 700.0 || high < 0.0 || low > 3000.0) return o;          // no fog, no light beams and no walls
    const float3 here = corner[id - first], down = float3(here.xy, -here.z) - c.position;
    const float w = dot(c.forward, down);
    o.at = float4(dot(c.right, down) / c.tanX + c.shift.x * w, dot(c.up, down) / c.tanY + c.shift.y * w, w * 0.5, w);
    o.now = OnScreen[id]; o.now.xy += c.shift * o.now.w;
    o.place = float4(down, here.z); o.eye = c.position.z;
    return o;
}

cbuffer Mirrored : register(b0) { float2 FlamePart; uint2 FlameSize; uint FlameScale; uint3 FlameUnused; };
Texture2D<float4> Wet : register(t0);
Texture2D<float4> Light : register(t1);
float4 FlamePs(Flame f) : SV_Target {
    const float2 from = f.now.xy / f.now.w * float2(0.5, -0.5) + 0.5;
    if (f.place.w < 0.0 || f.now.w < 1.0 || any(from != saturate(from)) || Wet[min(uint2(f.at.xy) * FlameScale, FlameSize - 1)].a < 0.5) discard;
    // what lies on the ground, like the ring under the ball, is seen directly
    const float3 light = Light[uint2(min(from * FlamePart, FlamePart - 1.0))].rgb * smoothstep(2.0, 10.0, f.place.w);
    if (max(light.r, max(light.g, light.b)) < 0.01) discard;
    return float4(min(light, 12.0), length(f.place.xyz) * f.place.w / max(f.place.w + f.eye, 1.0));
}
