// UE3 Ray Marched with ray tracing: real rays through the arena's shapes, for bounced light, shading and reflections.
// The shapes come from the game's own draws (see raytrace.cpp). Rays also reach what the picture doesn't show.

#define Layout "CBV(b0), SRV(t0), SRV(t1), UAV(u0), UAV(u1), UAV(u5), DescriptorTable(SRV(t2, numDescriptors = 9), UAV(u2, numDescriptors = 3), UAV(u6))," \
    "StaticSampler(s0, filter = FILTER_MIN_MAG_MIP_LINEAR, addressU = TEXTURE_ADDRESS_CLAMP, addressV = TEXTURE_ADDRESS_CLAMP, addressW = TEXTURE_ADDRESS_CLAMP)," \
    "StaticSampler(s1, filter = FILTER_MIN_MAG_MIP_POINT, addressU = TEXTURE_ADDRESS_CLAMP, addressV = TEXTURE_ADDRESS_CLAMP, addressW = TEXTURE_ADDRESS_CLAMP)"

cbuffer Settings : register(b0) {
    uint2 Size; uint Frame; uint Reset;
    uint Rays; uint MirrorRays; uint Moving; uint CellCount;    // Moving: triangles before this one belong to things that move
    uint From; uint To; uint Count; uint Every;                 // From, To and Count are only for Store
    uint2 Full;                                                 // every second pixel of the picture is used when Every is 2
};
float2 Spot(uint2 id) { return (id * Every + 0.5) / Full; }
struct Cell { uint key; uint rg; uint b; uint seen; };          // light remembered for a small piece of a surface

RaytracingAccelerationStructure Scene : register(t0);
ByteAddressBuffer Corners : register(t1);                       // 3 corners of 16 bytes for every triangle
RWStructuredBuffer<Cell> Cells : register(u0);
RWStructuredBuffer<float4> Mean : register(u1);                 // average light of the sky and of surfaces
Texture2D<float4> CameraRows : register(t2);
Texture2D<float> Z : register(t3);
Texture2D<float4> N : register(t4);
Texture2D<float3> Color : register(t5);
Texture2D<float> OldZ : register(t6);
Texture2D<float4> OldN : register(t7);
Texture2D<float3> OldColor : register(t8);                      // the last picture with its bounced light
Texture2D<float4> Fresh : register(t9);                         // this picture's shapes, only for Store
Texture2D<float4> Polish : register(t10);                       // which way a surface really faces, and how blurry its reflection is. Below zero: it has none. From 1 on: water
RWTexture2D<float4> LightOut : register(u2);
RWTexture2D<float4> MirrorOut : register(u3);
RWTexture2D<float> ReachOut : register(u6);                     // how far away the reflected thing is
RWByteAddressBuffer Votes : register(u5);                       // for every shape: how often the picture showed it, and how often it wasn't there
RWTexture2D<float4> Sky : register(u4);                         // the sky in every direction, as far as it was seen
SamplerState Linear : register(s0);
SamplerState Point : register(s1);

static const float Far = 60000.0, SkyAt = 24000.0, Pi = 3.14159265;
static const uint SkySize = 128;

struct Camera { float3 right; float tanX; float3 up; float tanY; float3 forward; float scale; float3 position; float offset; float2 shift; float2 unused; };
Camera GetCamera(uint at) {
    const float4 a = CameraRows[uint2(at, 0)], b = CameraRows[uint2(at + 1, 0)], c = CameraRows[uint2(at + 2, 0)], d = CameraRows[uint2(at + 3, 0)];
    const float4 e = CameraRows[uint2(at + 4, 0)];
    Camera o; o.shift = e.xy; o.unused = 0; o.right = a.xyz; o.tanX = a.w; o.up = b.xyz; o.tanY = b.w; o.forward = c.xyz; o.scale = c.w; o.position = d.xyz; o.offset = d.w;
    return o;
}
float3 Place(Camera c, float2 uv, float z) {
    const float2 n = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) - c.shift;
    return z * (c.forward + c.right * (n.x * c.tanX) + c.up * (n.y * c.tanY));
}
float3 Project(Camera c, float3 p) {
    const float z = dot(c.forward, p), w = max(z, 0.01);
    return float3((dot(c.right, p) / (w * c.tanX) + c.shift.x) * 0.5 + 0.5, 0.5 - (dot(c.up, p) / (w * c.tanY) + c.shift.y) * 0.5, z);
}
float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

uint Mix(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
struct Dice { uint state; };
float Roll(inout Dice d) { d.state = d.state * 747796405u + 2891336453u; return (Mix(d.state) >> 8) / 16777216.0; }
Dice Shake(uint2 p, uint n) { Dice d; d.state = Mix(p.x + Mix(p.y + Mix(n))); return d; }

// Even spread over pixels and time: fixed noise per pixel, moved on with the golden ratio.
float2 Spread(uint2 p, uint n) {
    const uint a = Mix(p.x + Mix(p.y * 31u + 7u));
    const float2 start = float2(a & 0xffff, a >> 16) / 65536.0;
    return frac(start + float2(0.7548776662, 0.5698402909) * float(n % 4096));
}

// ---------------------------------------------------------------- remembered light
float CellSize(uint level) { return level == 0 ? 20.0 : level == 1 ? 160.0 : level == 2 ? 640.0 : 2560.0; }
uint2 CellKey(float3 p, float3 n, uint level) {
    const int3 at = int3(floor(p / CellSize(level) + n * 0.3));       // a flat floor must not lie between two pieces
    const float3 a = abs(n);
    const uint side = a.x > a.y && a.x > a.z ? (n.x > 0 ? 0 : 1) : a.y > a.z ? (n.y > 0 ? 2 : 3) : (n.z > 0 ? 4 : 5);
    const uint h = Mix(asuint(at.x) + Mix(asuint(at.y) + Mix(asuint(at.z) * 8u + side + level * 77777u)));
    return uint2(h & (CellCount - 1), Mix(h ^ (asuint(at.x) * 73856093u) ^ (asuint(at.y) * 19349663u) ^ asuint(at.z)) | 1u);
}
void Learn(float3 p, float3 n, float3 c, uint level) {
    const uint2 k = CellKey(p, n, level);
    uint slot = 0xffffffff, oldest = 0xffffffff, age = 0;
    for (uint i = 0; i < 4; ++i) {
        const uint at = (k.x + i) & (CellCount - 1);
        if (Cells[at].key == k.y) { slot = at; break; }
        const uint since = Cells[at].key ? Frame - Cells[at].seen : 0x7fffffff;
        if (since >= age) { age = since; oldest = at; }
    }
    float3 before = 0; float count = 0;
    if (slot == 0xffffffff) slot = oldest;
    else { before = float3(f16tof32(Cells[slot].rg), f16tof32(Cells[slot].rg >> 16), f16tof32(Cells[slot].b)); count = Cells[slot].b >> 16; }
    count = min(count + 1.0, 24.0);
    const float3 now = lerp(before, min(c, 60.0), 1.0 / count);
    Cell o; o.key = k.y; o.rg = f32tof16(now.r) | f32tof16(now.g) << 16; o.b = f32tof16(now.b) | uint(count) << 16; o.seen = Frame;
    Cells[slot] = o;
}
bool Recall(float3 p, float3 n, uint level, out float3 c) {
    c = 0;
    const uint2 k = CellKey(p, n, level);
    for (uint i = 0; i < 4; ++i) {
        const Cell o = Cells[(k.x + i) & (CellCount - 1)];
        if (o.key != k.y) continue;
        c = float3(f16tof32(o.rg), f16tof32(o.rg >> 16), f16tof32(o.b));
        return true;
    }
    return false;
}

// Every direction as a place in a square, and back.
float2 Fold(float3 d) {
    d /= abs(d.x) + abs(d.y) + abs(d.z);
    if (d.z < 0.0) d.xy = (1.0 - abs(d.yx)) * float2(d.x >= 0.0 ? 1 : -1, d.y >= 0.0 ? 1 : -1);
    return d.xy * 0.5 + 0.5;
}
float3 SkyLight(float3 dir) {
    const float2 at = Fold(dir) * SkySize - 0.5; const int2 base = int2(floor(at)); const float2 f = at - base;
    float4 sum = 0;
    for (uint i = 0; i < 4; ++i) {
        const int2 o = int2(i & 1, i >> 1);
        const float4 s = Sky[clamp(base + o, 0, int(SkySize) - 1)];
        sum += float4(s.rgb, 1.0) * (s.a > 0.0 ? (o.x ? f.x : 1.0 - f.x) * (o.y ? f.y : 1.0 - f.y) : 0.0);
    }
    return lerp(Mean[0].rgb, sum.rgb / max(sum.a, 1e-3), saturate(sum.a * 4.0));
}

// ---------------------------------------------------------------- rays
struct Hit { float t; bool sky; uint triangle_; float3 normal; };

// Shapes are sorted into groups, see RayTracer::Judge. Leaves and fences are partly holes: every second ray ignores them.
static const uint Solid = 1, Thin = 2, Moves = 8, Everything = 0xff;
// Like the game, rays see walls only from the front.
#define Flags (RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_CULL_BACK_FACING_TRIANGLES)

Hit Shoot(float3 from, float3 dir, float least, float most, inout Dice dice, uint which) {
    RayDesc ray; ray.Origin = from; ray.Direction = dir; ray.TMin = least; ray.TMax = most;
    RayQuery<Flags> q;
    q.TraceRayInline(Scene, RAY_FLAG_NONE, which & (Roll(dice) < 0.5 ? ~Thin : Everything), ray);
    q.Proceed();
    Hit h; h.t = most; h.sky = true; h.triangle_ = 0; h.normal = -dir;
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return h;
    h.t = q.CommittedRayT(); h.sky = false; h.triangle_ = q.CommittedInstanceID() + q.CommittedPrimitiveIndex();
    const uint at = h.triangle_ * 48;
    const float3 a = asfloat(Corners.Load3(at)), b = asfloat(Corners.Load3(at + 16)), c = asfloat(Corners.Load3(at + 32));
    const float3 n = cross(b - a, c - a); const float l = length(n);
    h.normal = l > 1e-9 ? n / l : -dir;
    if (dot(h.normal, dir) > 0.0) h.normal = -h.normal;
    return h;
}

// The light that leaves a surface: from the picture when it is in there, otherwise from memory. w: 0 when it was never seen.
float4 LightFrom(Camera c, float3 world, float3 n, inout Dice dice) {
    const float3 s = Project(c, world - c.position);
    if (s.z > 5.0 && all(s.xy > 0.002) && all(s.xy < 0.998)) {
        const float z = Z.SampleLevel(Point, s.xy, 0);
        // tall grass stands a bit in front of the ground
        if (abs(z - s.z) < 0.008 * s.z + 3.0 || (world.z < 30.0 && s.z > z && s.z - z < 0.15 * s.z)) return float4(Color.SampleLevel(Linear, s.xy, 0), 1);
    }
    float3 got;
    float3 shake = float3(Roll(dice), Roll(dice), Roll(dice)) - 0.5;         // blends neighbors without steps
    shake -= n * dot(shake, n);
    for (uint level = 0; level < 4; ++level) if (Recall(world + shake * CellSize(level), n, level, got)) return float4(got, 1);
    return float4(Mean[1].rgb, 0);
}

// ---------------------------------------------------------------- are the shapes really there?
// Looks from the camera at a few places in the picture. A shape in front of what the picture shows can't be real: it is left over
// from the last arena, or the game never showed it. The answers are counted for every shape.
[RootSignature(Layout)]
[numthreads(8, 8, 1)]
void Look(uint2 id : SV_DispatchThreadID) {
    Dice dice = Shake(id, Frame + 31337);
    const uint block = Size.y > 1000 ? 8 : 4;
    const uint2 p = min(id * block + uint2(Roll(dice) * block, Roll(dice) * block), Size - 1);
    const Camera c = GetCamera(0);
    const float z = Z[p];
    const float3 here = Place(c, Spot(p), z), look = normalize(here);
    const float seen = z < Far ? length(here) : Far;
    RayDesc ray; ray.Origin = c.position; ray.Direction = look; ray.TMin = 1.0; ray.TMax = min(seen * 1.02 + 6.0, Far * 0.9);
    for (uint i = 0; i < 6; ++i) {
        RayQuery<Flags> q;
        q.TraceRayInline(Scene, RAY_FLAG_NONE, Everything, ray);
        q.Proceed();
        if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return;
        const uint shape = q.CommittedInstanceContributionToHitGroupIndex();
        const bool real = q.CommittedRayT() > seen * 0.97 - 6.0;
        Votes.InterlockedAdd(shape * 8 + (real ? 0 : 4), 1);
        if (real) return;
        ray.TMin = q.CommittedRayT() * 1.0005 + 0.5;
    }
}

// ---------------------------------------------------------------- keep what was seen
RWByteAddressBuffer Pool : register(u0);

// Moves fresh corners from the game's device into the list the rays use.
[RootSignature(Layout)]
[numthreads(64, 1, 1)]
void Store(uint id : SV_DispatchThreadID) {
    if (id >= Count) return;
    const uint from = From + id;
    Pool.Store4((To + id) * 16, asuint(Fresh[uint2(from % 4096, from / 4096)]));
}

[RootSignature(Layout)]
[numthreads(1, 1, 1)]
void Average() {
    float4 sky = 0, things = 0;
    for (uint y = 0; y < 18; ++y)
        for (uint x = 0; x < 32; ++x) {
            const uint2 p = uint2((x + 0.5) / 32.0 * Size.x, (y + 0.5) / 18.0 * Size.y);
            const float4 c = float4(min(Color[p], 4.0), 1.0);
            if (Z[p] >= SkyAt) sky += c; else things += c;
        }
    const float keep = Reset ? 0.0 : 0.97;
    if (sky.a > 4.0) Mean[0] = lerp(sky / sky.a, Mean[0], Mean[0].a > 0.0 ? keep : 0.0);
    else if (Reset || Mean[0].a == 0.0) Mean[0] = float4((sky.rgb + things.rgb) / 576.0, 0.0);
    if (things.a > 4.0) Mean[1] = lerp(things / things.a, Mean[1], Mean[1].a > 0.0 ? keep : 0.0);
}

// Every surface in the last picture remembers its light, for when it leaves the picture.
[RootSignature(Layout)]
[numthreads(8, 8, 1)]
void Memorize(uint2 id : SV_DispatchThreadID) {
    if (Reset) return;
    Dice dice = Shake(id, Frame);
    const uint2 p = min(id * 3 + uint2(Roll(dice) * 3.0, Roll(dice) * 3.0), Size - 1);
    const Camera c = GetCamera(5);
    const float z = OldZ[p];
    const float3 got = OldColor[p], there = Place(c, Spot(p), z);
    if (z >= SkyAt) {
        const uint2 at = min(uint2(Fold(normalize(there)) * SkySize), SkySize - 1);
        const float4 was = Sky[at];
        Sky[at] = float4(was.a > 0.0 ? lerp(was.rgb, min(got, 40.0), 0.15) : min(got, 40.0), 1.0);
        return;
    }
    const float3 world = there + c.position, n = OldN[p].xyz;
    if (max(abs(world.x), abs(world.y)) < 7500.0) Learn(world, n, got, 0);
    Learn(world, n, got, 1);
    const float rare = Roll(dice);                                       // the big pieces see enough anyway
    if (rare < 0.25) Learn(world, n, got, rare < 0.05 ? 3 : 2);
}

// ---------------------------------------------------------------- bounced light and shading
[RootSignature(Layout)]
[numthreads(8, 8, 1)]
void Bounce(uint2 id : SV_DispatchThreadID) {
    const Camera c = GetCamera(0);
    const float z = Z[id];
    if (z >= SkyAt) { LightOut[id] = float4(0, 0, 0, 1); return; }
    const float3 n = N[id].xyz, here = Place(c, Spot(id), z);
    const float3 from = here + c.position + n * (0.0015 * z + 0.4) - normalize(here) * (0.0005 * z);
    const float3 side = normalize(abs(n.z) < 0.9 ? cross(n, float3(0, 0, 1)) : cross(n, float3(1, 0, 0))), front = cross(n, side);
    Dice dice = Shake(id, Frame);
    const float contact = 260.0;
    float3 light = 0; float open = 0;
    for (uint i = 0; i < Rays; ++i) {
        const float2 e = Spread(id, Frame * Rays + i);
        const float r = sqrt(e.x), a = e.y * 2.0 * Pi;
        const float3 dir = side * (r * cos(a)) + front * (r * sin(a)) + n * sqrt(1.0 - e.x);
        Hit h;
        if (from.z > -20.0 && from.z < 45.0 && dir.z > 0.0) {
            // The pitch has several layers, like a floor and the grass above it. They must not take each other's light,
            // so close to the floor only cars and the ball count, and everything else from above the grass on.
            h = Shoot(from, dir, min((45.0 - from.z) / dir.z, 400.0), SkyAt, dice, Solid | Thin);
            const Hit near = Shoot(from, dir, 0.0, h.t, dice, Moves);
            if (!near.sky) h = near;
        } else h = Shoot(from, dir, 0.0, SkyAt, dice, Solid | Thin | Moves);
        // the game already lit everything with the sky, so only light from surfaces is new
        if (h.sky) { open += 1.0; continue; }
        const float3 got = LightFrom(c, from + dir * h.t, h.normal, dice).rgb;
        light += got * min(1.0, 14.0 / max(Luma(got), 1e-3));
        // the arena's own shadows are in the picture already, those of cars and the ball are not
        open += lerp(h.triangle_ < Moving ? 0.0 : 0.6, 1.0, smoothstep(0.0, 1.0, saturate(h.t / contact)));
    }
    LightOut[id] = float4(light, open) / Rays;
}

// ---------------------------------------------------------------- reflections
[RootSignature(Layout)]
[numthreads(8, 8, 1)]
void Mirror(uint2 id : SV_DispatchThreadID) {
    const Camera c = GetCamera(0);
    const float z = Z[id];
    const float4 n = Polish[id];
    MirrorOut[id] = 0; ReachOut[id] = 0;
    if (z >= SkyAt || n.w < 0.0) return;                            // nothing to see in most surfaces, so no ray either
    const float3 here = Place(c, Spot(id), z), look = normalize(here), flat = N[id].xyz;
    Dice dice = Shake(id, Frame + 7919);
    const float3 from = here + c.position + flat * (0.0015 * z + 0.4) - look * (0.0005 * z);
    const bool water = n.w >= 1.0;
    float4 sum = 0; float reach = 0;
    for (uint i = 0; i < MirrorRays; ++i) {
        const float2 e = Spread(id + 4099, Frame * MirrorRays + i);
        const float r = (n.w - (water ? 1.0 : 0.0)) * sqrt(e.x), a = e.y * 2.0 * Pi;
        float3 dir = reflect(look, n.xyz);
        if (water) dir = reflect(look, normalize(n.xyz + float3(cos(a), sin(a), 0) * r));  // wet ground stretches what it shows
        else {
            const float3 side = normalize(cross(dir, abs(dir.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
            dir = normalize(dir + side * (r * cos(a)) + cross(dir, side) * (r * sin(a)));
        }
        const float under = dot(dir, flat);
        if (under < 0.01) dir = normalize(dir + flat * (0.02 - under));
        const Hit h = Shoot(from, dir, 0.0, SkyAt, dice, Solid | Thin | Moves);
        // what was never seen stays out: there the game's own reflection is the better guess
        // and in water the lights far around are already there, only what moves or stands close by is missing
        const float close = !water || h.triangle_ < Moving ? 1.0 : 1.0 - smoothstep(150.0, 700.0, h.t);
        if (water && (h.sky || close <= 0.0)) { reach += min(h.t, SkyAt); continue; }
        float4 got;
        if (water) {
            // the side of a car or the ball that the camera doesn't see is dark, it faces the ground
            const float3 s = Project(c, from + dir * h.t - c.position);
            const bool shown = s.z > 5.0 && all(s.xy > 0.002) && all(s.xy < 0.998) && abs(Z.SampleLevel(Point, s.xy, 0) - s.z) < 0.02 * s.z + 4.0;
            got = float4(shown ? Color.SampleLevel(Linear, s.xy, 0) : h.triangle_ < Moving ? Mean[1].rgb * 0.2 : LightFrom(c, from + dir * h.t, h.normal, dice).rgb, close);
        } else got = h.sky ? float4(SkyLight(dir), 1) : LightFrom(c, from + dir * h.t, h.normal, dice);
        sum += float4(got.rgb * (got.w * min(1.0, 20.0 / max(Luma(got.rgb), 1e-3))), got.w); reach += min(h.t, SkyAt);
    }
    MirrorOut[id] = sum / MirrorRays; ReachOut[id] = reach / MirrorRays;
}
