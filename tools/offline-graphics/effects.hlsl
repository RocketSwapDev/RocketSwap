// UE3 Ray Marched: lighting added on top of the finished picture, from its colors and depth.
// Everything here is ray marched in screen space, so light from things outside the
// picture is not known. Positions are relative to the camera, along the world's axes.

cbuffer Settings : register(b0) {
    uint2 Size; uint2 Half;
    uint Frame; uint CameraKnown; uint Rays; uint Steps;
    float GiStrength; float AoStrength; float ReflectionStrength; float HazeStrength;
    float BeamStrength; float BloomStrength; float GradeStrength; float Sharpness;
    float Saturation; float Contrast; float Exposure; uint Reset;
    float4 Projection;          // used while the game's camera is unknown: tan x, tan y, depth scale, depth offset
    uint Flipped; uint PositionAt; uint BlurStep; uint Level;
    uint CameraAt; uint Scale; uint LightKnown; uint Moved;     // Scale: the light is worked out for every pixel (1) or every second one (2)
    float2 Shift; float2 DepthPart;                            // DepthPart: how much of the game's depth belongs to the picture
    uint2 Out; uint Upscaled; uint SurfaceKnown;               // Out: the size of the window, when the picture is drawn smaller. SurfaceKnown: the game's materials told what they reflect
    uint WithRays; uint Flaming; uint2 Spare;                   // WithRays: rays were traced. Flaming: there are flames to show in wet ground
};

struct Camera { float3 right; float tanX; float3 up; float tanY; float3 forward; float scale; float3 position; float offset; float2 shift; float2 unused; };    // shift: the picture is moved by a part of a pixel

SamplerState Linear : register(s0);
SamplerState Point : register(s1);

static const float Far = 60000.0, SkyAt = 24000.0;      // the sky and mountains behind the arena aren't lit like a room
static const float Pi = 3.14159265;

float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float Max3(float3 c) { return max(c.r, max(c.g, c.b)); }
float3 ToLinear(float3 c) { return c <= 0.04045 ? c / 12.92 : pow(abs(c + 0.055) / 1.055, 2.4); }
float3 ToScreen(float3 c) { c = saturate(c); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
// The game already squeezed its light into a picture. This guesses the light back, so bright things count as lamps.
float3 Expand(float3 c) { return c / (1.15 - Max3(c)); }
float3 Compress(float3 c) { return c * 1.15 / (1.0 + Max3(c)); }

float Noise(uint2 p, uint n) {
    const float2 q = float2(p) + 5.588238 * float(n % 64);
    return frac(52.9829189 * frac(dot(q, float2(0.06711056, 0.00583715))));
}
float2 Noise2(uint2 p, uint n) {
    uint x = p.x * 1973u + p.y * 9277u + n * 26699u | 1u;
    x = (x ^ 61u) ^ (x >> 16); x *= 9u; x ^= x >> 4; x *= 0x27d4eb2du; x ^= x >> 15;
    const uint y = x * 1664525u + 1013904223u;
    return float2(x & 0xffffff, (y >> 8) & 0xffffff) / 16777216.0;
}

float3 Place(Camera c, float2 uv, float z) {
    const float2 n = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) - c.shift;
    return z * (c.forward + c.right * (n.x * c.tanX) + c.up * (n.y * c.tanY));
}
// Screen position and distance of a point relative to the camera.
float3 Project(Camera c, float3 p) {
    const float z = dot(c.forward, p);
    const float w = max(z, 0.01);
    return float3((dot(c.right, p) / (w * c.tanX) + c.shift.x) * 0.5 + 0.5, 0.5 - (dot(c.up, p) / (w * c.tanY) + c.shift.y) * 0.5, z);
}

// ---------------------------------------------------------------- camera
ByteAddressBuffer CameraNow : register(t0);
StructuredBuffer<Camera> CameraBefore : register(t1);
RWStructuredBuffer<Camera> Cameras : register(u0);

[numthreads(1, 1, 1)]
void PrepareCamera() {
    Camera c;
    if (CameraKnown) {
        float4x4 m = float4x4(asfloat(CameraNow.Load4(CameraAt)), asfloat(CameraNow.Load4(CameraAt + 16)),
                              asfloat(CameraNow.Load4(CameraAt + 32)), asfloat(CameraNow.Load4(CameraAt + 48)));
        if (!Flipped) m = transpose(m);          // now every row gives one clip coordinate
        const float x = length(m[0].xyz), y = length(m[1].xyz);
        c.right = m[0].xyz / x; c.up = m[1].xyz / y; c.forward = normalize(m[3].xyz);
        c.tanX = 1.0 / x; c.tanY = 1.0 / y;
        c.scale = dot(m[2].xyz, c.forward); c.offset = m[2].w - c.scale * m[3].w;
        c.position = -(c.right * (m[0].w / x) + c.up * (m[1].w / y) + c.forward * m[3].w);
        if (PositionAt == 1) c.position -= asfloat(CameraNow.Load3(CameraAt + 80));
        if (PositionAt == 2) c.position += asfloat(CameraNow.Load3(CameraAt + 64));
    } else {
        c.right = float3(1, 0, 0); c.up = float3(0, 1, 0); c.forward = float3(0, 0, 1); c.position = 0;
        c.tanX = Projection.x; c.tanY = Projection.y; c.scale = Projection.z; c.offset = Projection.w;
    }
    c.shift = Shift; c.unused = 0;
    Camera before = c;
    if (!Reset) before = CameraBefore[0];
    Cameras[0] = c; Cameras[1] = before;
}

StructuredBuffer<Camera> Cam : register(t0);

// ---------------------------------------------------------------- depth and color
#ifdef MSAA
Texture2DMS<float> GameDepth : register(t1);
#define DEPTH(p) GameDepth.Load(p, 0)
#else
Texture2D<float> GameDepth : register(t1);
#define DEPTH(p) GameDepth.Load(int3(p, 0))
#endif
RWTexture2D<float> DistanceOut : register(u0);

[numthreads(8, 8, 1)]
void Distance(uint2 id : SV_DispatchThreadID) {
    uint w, h;
#ifdef MSAA
    uint samples; GameDepth.GetDimensions(w, h, samples);
#else
    GameDepth.GetDimensions(w, h);
#endif
    const float d = DEPTH(min(uint2(id * DepthPart / Size), uint2(w, h) - 1));
    const float k = d - Cam[0].scale;
    const float z = Cam[0].offset / (abs(k) < 1e-9 ? 1e-9 : k);
    DistanceOut[id] = z > 0.0 && z < Far ? z : Far;
}

Texture2D<float> Z : register(t1);           // full size
Texture2D<float4> Picture : register(t2);
RWTexture2D<float> HalfZ : register(u0);
RWTexture2D<float3> HalfColor : register(u1);
Texture2D<float4> SceneLight : register(t3); // the game's own light values, from before its film look
StructuredBuffer<float> MatchNow : register(t4);
StructuredBuffer<float> MatchBefore : register(t4);
RWStructuredBuffer<float> MatchOut : register(u0);

// How the game's light values compare to the finished picture, measured where the picture is neither black nor white.
[numthreads(1, 1, 1)]
void Match() {
    float sum = 0, count = 0;
    for (uint y = 0; y < 36; ++y)
        for (uint x = 0; x < 64; ++x) {
            const uint2 p = uint2((x + 0.5) / 64.0 * Size.x, (y + 0.5) / 36.0 * Size.y);
            const float3 shown = ToLinear(Picture[p].rgb), real = max(SceneLight[p].rgb, 0.0);
            const float m = Max3(shown), l = Luma(real);
            if (m < 0.01 || m > 0.6 || l < 1e-4 || !(l < 1e4)) continue;
            sum += log2(Luma(Expand(shown)) / l); count += 1.0;
        }
    const float now = count > 50.0 ? clamp(exp2(sum / count), 0.02, 50.0) : (Reset ? 1.0 : MatchBefore[0]);
    MatchOut[0] = Reset ? now : lerp(MatchBefore[0], now, 0.1);
}

// The light of one pixel. A finished picture can't tell bright paint from a lamp, both are just full. The game's own values can.
float3 LightAt(uint2 p) {
    const float3 shown = ToLinear(Picture[p].rgb), c = Expand(shown);
    if (!LightKnown) return c;
    const float l = Luma(max(SceneLight[p].rgb, 0.0)) * MatchNow[0];
    return c * lerp(1.0, clamp(l / max(Luma(c), 1e-3), 0.25, 8.0), smoothstep(0.45, 0.9, Max3(shown)));
}

[numthreads(8, 8, 1)]
void Shrink(uint2 id : SV_DispatchThreadID) {
    const uint2 p = id * Scale;
    // one real pixel, never a mix of near and far
    HalfZ[id] = Z[min(p, Size - 1)];
    float3 sum = 0;
    for (uint i = 0; i < 4; ++i) sum += LightAt(min(p + uint2(i & 1, i >> 1) * (Scale - 1), Size - 1));
    HalfColor[id] = sum * 0.25;
}

// ---------------------------------------------------------------- normals
RWTexture2D<float4> NormalOut : register(u0);

float3 Slope(Camera c, int2 p, int reach) {
    // The side that bends least belongs to the same surface.
    const float z = Z[p];
    const float3 here = Place(c, (p + 0.5) / Size, z);
    const int2 l = max(p - int2(reach, 0), 0), r = min(p + int2(reach, 0), int2(Size) - 1);
    const int2 t = max(p - int2(0, reach), 0), b = min(p + int2(0, reach), int2(Size) - 1);
    const float zl = Z[l], zr = Z[r], zt = Z[t], zb = Z[b];
    // at the edge of the picture there is only one side
    const bool left = r.x == p.x || (l.x != p.x && abs(zl - z) < abs(zr - z)), top = b.y == p.y || (t.y != p.y && abs(zt - z) < abs(zb - z));
    const float3 x = left ? here - Place(c, (l + 0.5) / Size, zl) : Place(c, (r + 0.5) / Size, zr) - here;
    const float3 y = top ? here - Place(c, (t + 0.5) / Size, zt) : Place(c, (b + 0.5) / Size, zb) - here;
    float3 n = cross(x, y);
    const float len = length(n);
    n = len > 1e-12 ? n / len : -normalize(here);
    return dot(n, here) > 0.0 ? -n : n;
}

Texture2D<float4> Driving : register(t2);    // a: 1 on cars and the ball, when that is known

[numthreads(8, 8, 1)]
void Normals(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0];
    const int2 p = min(id * Scale, Size - 1);
    if (Z[p] >= SkyAt) { NormalOut[id] = float4(0, 0, 0, 1); return; }
    const float3 n = Slope(c, p, 1), here = Place(c, (p + 0.5) / Size, Z[p]);
    float3 sum = n;
    static const int2 around[8] = {{3, 1}, {-1, 3}, {-3, -1}, {1, -3}, {6, 5}, {-5, 6}, {-6, -5}, {5, -6}};
    for (uint i = 0; i < 8; ++i) {
        const int2 q = clamp(p + around[i], 0, int2(Size) - 1);
        // the same surface: about as far away, or on the same plane like the far end of a floor
        if (abs(Z[q] - Z[p]) < 0.05 * Z[p] || abs(dot(Place(c, (q + 0.5) / Size, Z[q]) - here, n)) < 0.003 * Z[p]) sum += Slope(c, q, 1);
    }
    const float together = length(sum) / 9.0;                       // 1 on smooth things, low on grass and crowds
    const float rough = saturate((1.0 - together) * 4.0);
    const float3 wide = normalize(sum + Slope(c, p, 4) * 2.0 + 1e-6);
    float3 face = normalize(lerp(n, wide, saturate(rough * 1.5)));
    if (CameraKnown) {
        // The pitch is flat, its grass isn't: blades and a second layer just above the floor seem to face everywhere, which gives
        // dark and colored blocks. So where everything around lies as low as the grass, the surface faces up.
        const float3 up = float3(0, 0, 1);
        const float height = dot(here, up) + c.position.z;
        const float tall = lerp(20.0, 34.0, smoothstep(700.0, 1300.0, Z[p]));       // the second layer is taller, and only there from far away
        float low = height > -15.0 && height < tall && !(Moved && Driving[p].w > 0.5) ? 1.0 : 0.0;
        if (low > 0.0) {
            for (uint j = 0; j < 12; ++j) {
                const float a = j * 2.39996, r = 4.0 + 2.5 * j;
                const int2 q = clamp(p + int2(float2(cos(a), sin(a)) * r), 0, int2(Size) - 1);
                const float h = dot(Place(c, (q + 0.5) / Size, Z[q]), up) + c.position.z;
                low += h > -20.0 && h < tall + 4.0 ? 1.0 : 0.0;
            }
            face = normalize(lerp(face, up, smoothstep(0.7, 0.95, low / 13.0) * (1.0 - smoothstep(tall - 5.0, tall, height)) + 1e-4));
        }
    }
    NormalOut[id] = float4(face, rough);
}

// ---------------------------------------------------------------- what things are made of
// The game's own materials say it, see surface.cpp. Tires, nets and walls show nothing, paint, glass and wet floors do.
Texture2D<float4> Facing : register(t2);     // where the surface faces, with its small bumps
Texture2D<float4> WithGray : register(t3);   // its color when the game's reflection image is plain gray
Texture2D<float4> WithBlack : register(t4);  // and when it is black
Texture2D<float4> Gloss : register(t5);      // rgb: how strong highlights are. a: how sharp, below a half for things the game's artists marked as polished
Texture2D<float4> Plain : register(t6);      // the game's light values before smoke, beams and the like
Texture2D<float4> LightNow : register(t7);   // and after them
Texture2D<float4> Movers : register(t8);
RWTexture2D<float4> ShineOut : register(u0); // rgb: root of how much is reflected. a: how blurry
RWTexture2D<float4> FakeOut : register(u1);  // the part of the picture that is the game's own reflection

Texture2D<float4> Flat : register(t9);       // where the surface faces without them, from the distance
Texture2D<float3> Around : register(t10);

[numthreads(8, 8, 1)]
void Surface(uint2 id : SV_DispatchThreadID) {
    ShineOut[id] = 0; FakeOut[id] = 0;
    const float z = Z[id];
    if (z >= SkyAt) return;
    const float3 here = Place(Cam[0], (id + 0.5) / Size, z), look = normalize(here);
    const uint2 h = min(id / Scale, Half - 1);
    const float4 n = Flat[h];
    const float k = 1.0 - saturate(-dot(Slope(Cam[0], id, 1), look)), clean = 1.0 - smoothstep(0.45, 0.75, n.w);
    const float varnish = 0.09 + 0.91 * k * k * k * k * k;                    // every smooth thing mirrors more when looked at from the side
    const bool mover = Moved && Movers[id].w > 0.5, ground = CameraKnown && n.z > 0.9 && abs(here.z + Cam[0].position.z) < 25.0;
    const float light = smoothstep(0.02, 0.15, Luma(Around[h]));              // tires and black plastic are darker and duller than paint

    const uint2 p = min(uint2((id + 0.5) * DepthPart / Size), uint2(DepthPart) - 1);
    float3 told = 0; float most = 0.0; bool painted = true, ball = false;
    if (SurfaceKnown) {
        const float3 gray = WithGray[p].rgb; const float4 gloss = Gloss[p];
        painted = any(gray > 0.0);
        if (painted) { told = saturate((gray - WithBlack[p].rgb) * 1.992); ball = mover && gloss.a < 0.25; }
        else {
            // No reflection image, but sharp and strong highlights, like on rims. Tires, nets and bricks have wide or weak ones.
            const float sharp = saturate((gloss.a - 0.501961) / 0.498039);
            told = min(gloss.rgb, 1.0) * smoothstep(40.0, 200.0, sharp * sharp * 500.0);
        }
        most = Max3(told);
    }
    if (mover) {
        const float part = !SurfaceKnown || painted ? lerp(0.9, 2.2, light) : 0.9 * light * smoothstep(0.1, 0.4, most);
        ShineOut[id] = float4(sqrt(min(varnish * part * (ball ? 0.7 : 1.0), 0.9)).xxx, ball ? 0.16 : 0.024);
        return;
    }
    // Only what the game itself shows with a reflection gets one.
    const float some = SurfaceKnown ? smoothstep(0.015, 0.10, most) : 1.0;
    float share = 0.35 * varnish * some * clean, blurry = 0.12 + 0.48 * n.w;
    // 0 on grass, which shows nothing, however damp it is. Close by it is uneven, far away it is a smooth layer a bit above the floor.
    const float even = (1.0 - smoothstep(0.15, 0.45, n.w)) * (1.0 - smoothstep(4.0, 8.0, here.z + Cam[0].position.z));
    if (ground && !SurfaceKnown) share *= 0.18 * even;
    else if (ground) {
        // Wet and polished ground: the game's own colors of the lights around stay. What they never show are the cars and the ball,
        // so those are added, soft and rippled like in water, never like in a clean mirror. Puddles show more than damp ground.
        const float much = painted ? Luma(told) : 0.0, wet = even * smoothstep(0.01, 0.025, much) * lerp(0.35, 1.0, smoothstep(0.06, 0.2, much));
        share = wet * max(0.30 + 0.6 * k * k * k, much); blurry = lerp(0.42, 0.28, wet);
        const float3 plain = Plain[p].rgb, now = LightKnown ? LightNow[p].rgb : plain;
        if (wet > 0.0) FakeOut[id] = float4(clamp(clamp(plain - WithBlack[p].rgb, 0.0, told * 1.2) / max(max(plain, now), 1e-4), 0.0, 0.95), 1);
    }
    ShineOut[id] = float4(sqrt(min(share, 0.9)).xxx, saturate(blurry));
}

// For every ray: which way the surface really faces, and how blurry its reflection is. Below zero: it reflects nothing.
Texture2D<float> PolishZ : register(t1);
Texture2D<float4> PolishN : register(t3);
Texture2D<float4> ShineAll : register(t4);
Texture2D<float4> Water : register(t5);      // a: how wet the ground is
RWTexture2D<float4> PolishOut : register(u0);

[numthreads(8, 8, 1)]
void Polish(uint2 id : SV_DispatchThreadID) {
    PolishOut[id] = float4(0, 0, 1, -1);
    if (PolishZ[id] >= SkyAt) return;
    uint2 at = min(id * Scale, Size - 1); float most = -1.0;
    for (uint i = 0; i < 4; ++i) {
        const uint2 q = min(id * Scale + uint2(i & 1, i >> 1) * (Scale - 1), Size - 1);
        const float m = Max3(ShineAll[q].rgb);
        if (m > most + 0.02) { most = m; at = q; }
    }
    if (most < 0.055) return;
    const float4 n = PolishN[id];
    float3 face = n.xyz;
    const float3 look = normalize(Place(Cam[0], (id * Scale + 0.5) / Size, 1.0));
    const float height = PolishZ[id] * dot(Place(Cam[0], (id * Scale + 0.5) / Size, 1.0), float3(0, 0, 1)) + Cam[0].position.z;
    if (SurfaceKnown && CameraKnown && n.z > 0.97 && abs(height) < 25.0) {
        // The ground's small bumps, which make water look like water. Some of the game's floors lean a few degrees as a whole,
        // which nobody notices in a blurry picture, but in a real mirror the ball would show up next to itself. So only what
        // differs from the surroundings counts.
        const float2 to = DepthPart / Size;
        const float3 told = Facing[min(uint2((at + 0.5) * to), uint2(DepthPart) - 1)].xyz * 2.0 - 1.0;
        float3 usual = 0; float count = 0.0;
        for (uint j = 0; j < 12; ++j) {
            const float a = j * 2.39996, r = 6.0 + 3.5 * j;
            const int2 q = clamp(int2((at + 0.5 + float2(cos(a), sin(a)) * r) * to), 0, int2(DepthPart) - 1);
            const float3 t = Facing[q].xyz * 2.0 - 1.0;
            if (dot(t, t) > 0.25 && dot(normalize(t), n.xyz) > 0.9) { usual += t; count += 1.0; }
        }
        if (count > 5.0 && dot(told, told) > 0.25) {
            const float3 bump = told - usual / count;
            face = normalize(n.xyz + bump * (0.8 * min(1.0, 0.05 / max(length(bump), 1e-4))));
        }
    }
    const float away = dot(face, look);
    if (away > -0.02) face = normalize(face - look * (away + 0.02));       // bumps can't face away from the camera
    // above 1: water, which only shows what moves or stands close by
    PolishOut[id] = float4(face, ShineAll[at].a * 0.25 + 0.10 * n.w * n.w + (Water[at].a > 0.5 ? 1.0 : 0.0));
}

// ---------------------------------------------------------------- light from the surroundings
Texture2D<float> Hz : register(t1);
Texture2D<float4> N : register(t2);
Texture2D<float3> ColorNow : register(t3);
Texture2D<float3> ColorBefore : register(t4);
RWTexture2D<float4> LightOut : register(u0);

// Walks a ray through the picture. Returns where it hit, or a negative x.
float3 March(Camera c, float3 from, float3 dir, float reach, uint steps, float shift, float curve, float thick) {
    float last = 0.0;
    for (uint i = 0; i < steps; ++i) {
        const float t = reach * pow((i + shift) / steps, curve);
        const float3 q = Project(c, from + dir * t);
        if (q.z < 1.0 || any(q.xy != saturate(q.xy))) return float3(-1, 0, t);
        const float behind = q.z - Hz.SampleLevel(Point, q.xy, 0);
        if (behind > 0.004 * q.z && behind < thick + 0.02 * q.z + (t - last)) {
            float lo = last, hi = t;
            for (uint k = 0; k < 4; ++k) {
                const float mid = (lo + hi) * 0.5;
                const float3 m = Project(c, from + dir * mid);
                if (m.z > Hz.SampleLevel(Point, m.xy, 0)) hi = mid; else lo = mid;
            }
            const float3 hit = Project(c, from + dir * hi);
            return float3(hit.xy, hi);
        }
        last = t;
    }
    return float3(-1, 0, reach);
}

[numthreads(8, 8, 1)]
void Bounce(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0], old = Cam[1];
    const float z = Hz[id];
    if (z >= SkyAt) { LightOut[id] = float4(0, 0, 0, 1); return; }
    const float4 n = N[id];
    const float2 uv = (id * Scale + 0.5) / Size;
    const float3 here = Place(c, uv, z); float3 from = here + n.xyz * (0.004 * z + 0.5);
    // Blades of grass shade each other in the game's own picture already. Here they would make the pitch black, so the look around starts above them.
    const float tall = from.z + c.position.z;
    if (CameraKnown && tall > -15.0 && n.z > 0.9) from.z += max(18.0 - tall, 0.0) * smoothstep(0.1, 0.4, n.w);
    const float3 side = normalize(abs(n.z) < 0.9 ? cross(n.xyz, float3(0, 0, 1)) : cross(n.xyz, float3(1, 0, 0)));
    const float3 front = cross(n.xyz, side);
    const float reach = clamp(z * 1.4, 400.0, 5000.0), contact = clamp(z * 0.12, 30.0, 220.0);
    float3 light = 0; float open = 0;
    for (uint i = 0; i < Rays; ++i) {
        const float2 e = frac(Noise2(id, 0) + float2(0.7548776662, 0.5698402909) * float(Frame * Rays + i));
        const float r = sqrt(e.x), a = e.y * 2.0 * Pi;
        const float3 dir = side * (r * cos(a)) + front * (r * sin(a)) + n.xyz * sqrt(1.0 - e.x);
        const float3 hit = March(c, from, dir, reach, Steps, 0.35 + 0.65 * Noise(id, Frame + i * 7), 2.2, clamp(z * 0.05, 14.0, 60.0));
        if (hit.x < 0.0) { open += 1.0; continue; }
        // what was there a moment ago already holds its own bounced light, so light keeps bouncing
        const float3 there = Place(c, hit.xy, Hz.SampleLevel(Point, hit.xy, 0));
        const float3 was = Project(old, there + c.position - old.position);
        const bool seen = all(was.xy == saturate(was.xy)) && !Reset;
        const float3 got = seen ? ColorBefore.SampleLevel(Linear, was.xy, 0) : ColorNow.SampleLevel(Linear, hit.xy, 0);
        light += min(got, 8.0);
        open += smoothstep(0.0, 1.0, saturate(hit.z / contact));
    }
    LightOut[id] = float4(light, open) / Rays;
}

// Traced rays don't know grass blades and small bumps. The picture does, so its shading stays and the rays add what they know better:
// light and shadows from things the picture doesn't show. They hit whole leaves, also where those have holes, so rough things get less of it.
Texture2D<float4> Traced : register(t3);
Texture2D<float4> Drawn : register(t4);
[numthreads(8, 8, 1)]
void Merge(uint2 id : SV_DispatchThreadID) {
    const float4 t = Traced[id];
    LightOut[id] = float4(t.rgb, lerp(t.a, 1.0, 0.6 * saturate(N[id].w)) * Drawn[id].a);
}

Texture2D<float4> Polished : register(t8);
Texture2D<float4> Moving : register(t7);
RWTexture2D<float> ReachOut : register(u1);          // how far away the reflected thing is
Texture2D<float4> RayMirror : register(t4);          // cars and the ball in wet ground, when rays looked for them
Texture2D<float> RayReach : register(t5);

Texture2D<float4> Flames : register(t9);             // rgb: flames and the like, upside down on wet ground. a: how far away they are

// The light of flames where a bent ray ends, and how far away they are. Right at the ground they are sharp, higher up blurry and stretched.
float4 Burning(Camera c, uint2 id, float3 here, float3 look, float3 flat, float3 dir) {
    static const int2 around[5] = {{0, 0}, {0, 9}, {0, -9}, {7, 0}, {-7, 0}};
    float reach = 0.0;
    for (uint i = 0; i < 5; ++i) reach = max(reach, Flames[clamp(int2(id) + around[i], 0, int2(Half) - 1)].a);
    if (reach <= 0.0) return 0.0;
    float3 straight = here + reflect(look, flat) * reach, bent = here + dir * reach;
    straight.z = 2.0 * here.z - straight.z; bent.z = 2.0 * here.z - bent.z;
    const float2 uv = (id + 0.5) / Half + Project(c, bent).xy - Project(c, straight).xy;
    return Flames.SampleLevel(Linear, uv, 0) * float4(0.45, 0.45, 0.45, 1);     // dimmer than the flames themselves, so their shape stays visible
}

[numthreads(8, 8, 1)]
void Reflect(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0];
    const float z = Hz[id];
    const float4 n = Polished[id];
    LightOut[id] = 0; ReachOut[id] = 0;
    if (z >= SkyAt || n.w < 0.0) return;
    const float3 here = Place(c, (id * Scale + 0.5) / Size, z), look = normalize(here), flat = N[id].xyz;
    const float2 e = Noise2(id, Frame % 64); const bool water = n.w >= 1.0;
    const float r = (n.w - (water ? 1.0 : 0.0)) * sqrt(e.x), a = e.y * 2.0 * Pi;
    float3 dir = reflect(look, n.xyz);
    if (water) dir = reflect(look, normalize(n.xyz + float3(cos(a), sin(a), 0) * r));      // wet ground stretches what it shows
    else {
        const float3 side = normalize(cross(dir, abs(dir.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
        dir = normalize(dir + side * (r * cos(a)) + cross(dir, side) * (r * sin(a)));
    }
    const float under = dot(dir, flat);
    if (under < 0.01) dir = normalize(dir + flat * (0.02 - under));
    float4 fire = 0.0;
    if (Flaming && water) { fire = Burning(c, id, here, look, flat, dir); LightOut[id] = float4(fire.rgb, 0); ReachOut[id] = fire.a; }
    if (WithRays && water && RayMirror[id].a > 0.0) {
        // not what burns behind the car
        LightOut[id] = RayMirror[id] + float4(fire.rgb * saturate((RayReach[id] + 60.0 - fire.a) / 60.0), 0); ReachOut[id] = RayReach[id];
        return;
    }
    const float toward = saturate(-dot(dir, look));                  // rays that come back at the camera show nothing
    const float3 hit = March(c, here + flat * (0.003 * z + 0.5), dir, clamp(z * 4.0, water ? 7000.0 : 1500.0, 14000.0), Steps * 3, Noise(id, Frame), water ? 2.0 : 1.7, water ? 150.0 : 20.0);     // a car is thick, its reflection must not show what is behind it
    if (hit.x < 0.0) return;
    const float2 edge = saturate(min(hit.xy, 1.0 - hit.xy) * 8.0);
    float sure = edge.x * edge.y * (1.0 - smoothstep(0.5, 0.95, toward));
    const float3 got = min(ColorNow.SampleLevel(Linear, hit.xy, 0), 12.0); float cover = sure;
    if (water) {
        if (Place(c, hit.xy, Hz.SampleLevel(Point, hit.xy, 0)).z + c.position.z < 12.0) return;          // the ground doesn't mirror itself
        // The game's own reflection already shows the arena, but always the same picture of it. So cars, the ball and things close by take
        // its place, and from far away only what shines is added on top, like signs, arrows that move and lamps.
        const bool mover = Moved && Moving[min(uint2(hit.xy * Size), Size - 1)].w > 0.5;
        if (WithRays && mover) return;                                                                   // the rays know better
        const float close = mover ? 1.0 : 1.0 - smoothstep(150.0, 700.0, hit.z);
        cover = sure * close; sure *= lerp(0.9 * smoothstep(0.1, 0.7, Luma(got)), 1.0, close);
    }
    LightOut[id] = float4(max(got * sure, fire.rgb), cover); ReachOut[id] = hit.z;       // not added: the picture can show the same flames
}

// ---------------------------------------------------------------- calm the noise
Texture2D<float4> Fresh : register(t3);
Texture2D<float4> History : register(t4);
Texture2D<float> OldZ : register(t5);
Texture2D<float> Age : register(t6);
Texture2D<float4> Moves : register(t7);      // where moving things were in the last picture: place, distance, and 1 if it is one
RWTexture2D<float> AgeOut : register(u1);

[numthreads(8, 8, 1)]
void Settle(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0], old = Cam[1];
    const float z = Hz[id];
    const float4 now = Fresh[id];
    if (z >= SkyAt) { LightOut[id] = now; AgeOut[id] = 0; return; }
    float3 was = Project(old, Place(c, (id * Scale + 0.5) / Size, z) + c.position - old.position);
    const float4 moved = Moved ? Moves[min(id * Scale, Size - 1)] : 0.0;
    if (moved.w > 0.5) was = float3(moved.xy + old.shift * float2(0.5, -0.5), moved.z);
    float4 mean = 0, square = 0; float count = 0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            const int2 q = clamp(int2(id) + int2(x, y), 0, int2(Half) - 1);
            if (abs(Hz[q] - z) > 0.08 * z) continue;
            const float4 v = Fresh[q];
            mean += v; square += v * v; count += 1.0;
        }
    mean /= count;
    const float4 spread = sqrt(max(square / count - mean * mean, 0.0));
    float age = 0; float4 past = now;
    if (!Reset && all(was.xy == saturate(was.xy)) && abs(OldZ.SampleLevel(Point, was.xy, 0) - was.z) < 0.03 * was.z + 2.0) {
        age = Age.SampleLevel(Point, was.xy, 0) * 32.0;
        past = clamp(History.SampleLevel(Linear, was.xy, 0), mean - spread * 1.25 - 0.01, mean + spread * 1.25 + 0.01);
    }
    age = min(age + 1.0, 28.0);
    LightOut[id] = lerp(past, now, 1.0 / age);
    AgeOut[id] = age / 32.0;
}

// The same for reflections. What a flat floor shows lies behind it like behind a window, so it moves like something far away.
Texture2D<float> Reach : register(t9);

[numthreads(8, 8, 1)]
void SettleMirror(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0], old = Cam[1];
    const float z = Hz[id];
    const float4 now = Fresh[id], polish = Polished[id];
    if (z >= SkyAt || polish.w < 0.0) { LightOut[id] = 0; AgeOut[id] = 0; return; }
    const float3 here = Place(c, (id * Scale + 0.5) / Size, z), gone = c.position - old.position;
    const float4 moved = Moved ? Moves[min(id * Scale, Size - 1)] : 0.0;
    float4 mean = 0, square = 0; float count = 0, far = 0, hits = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            const int2 q = clamp(int2(id) + int2(x, y), 0, int2(Half) - 1);
            if (abs(Hz[q] - z) > 0.08 * z || Polished[q].w < 0.0) continue;
            const float4 v = Fresh[q];
            mean += v; square += v * v; count += 1.0;
            if (Reach[q] > 0.0) { far += Reach[q]; hits += 1.0; }
        }
    mean /= max(count, 1.0);
    const float4 spread = sqrt(max(square / max(count, 1.0) - mean * mean, 0.0));
    float3 was = Project(old, here + gone);
    bool good = all(was.xy == saturate(was.xy)) && abs(OldZ.SampleLevel(Point, was.xy, 0) - was.z) < 0.03 * was.z + 2.0;
    if (moved.w > 0.5) {
        was = float3(moved.xy + old.shift * float2(0.5, -0.5), moved.z);
        good = all(was.xy == saturate(was.xy)) && abs(OldZ.SampleLevel(Point, was.xy, 0) - was.z) < 0.03 * was.z + 2.0;
    } else if (hits > 0.0 && polish.w < 0.05) {
        // in curved things like the ball the image lies elsewhere
        float even = 1.0;
        for (uint i = 0; i < 4; ++i) even = min(even, dot(N[clamp(int2(id) + int2(i < 2 ? 12 : 0, i < 2 ? 0 : 12) * (i & 1 ? 1 : -1), 0, int2(Half) - 1)].xyz, N[id].xyz));
        const float3 behind = Project(old, here * (1.0 + far / hits / length(here)) + gone);
        if (even > 0.9985 && all(behind.xy == saturate(behind.xy)) && behind.z > 1.0) {
            // only when the same flat floor was there
            const float3 ground = Place(old, behind.xy, OldZ.SampleLevel(Point, behind.xy, 0)) - gone - here;
            if (abs(dot(ground, N[id].xyz)) < 1.5 + 0.004 * z) { was = behind; good = true; }
        }
    }
    float age = 0; float4 past = now;
    if (!Reset && good) {
        age = Age.SampleLevel(Point, was.xy, 0) * 32.0;
        past = clamp(History.SampleLevel(Linear, was.xy, 0), mean - spread * 1.5 - 0.01, mean + spread * 1.5 + 0.01);
    }
    age = min(age + 1.0, lerp(10.0, 24.0, saturate(polish.w * 20.0)));
    LightOut[id] = lerp(past, now, 1.0 / age);
    AgeOut[id] = age / 32.0;
}

[numthreads(8, 8, 1)]
void BlurMirror(uint2 id : SV_DispatchThreadID) {
    const float z = Hz[id];
    const float4 mid = Fresh[id], n = Polished[id];
    LightOut[id] = mid;
    if (z >= SkyAt || n.w < 0.0) return;
    const float wide = BlurStep > 1 && n.w < 1.0 ? 0.0 : saturate(n.w * 25.0 - 0.05);      // sharp ones stay sharp, wet ground is the softest
    if (wide <= 0.0) return;
    const float3 here = Place(Cam[0], (id * Scale + 0.5) / Size, z);
    float4 sum = mid * 4.0; float total = 4.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            const int2 q = int2(id) + int2(x, y) * int(BlurStep);
            if (any(q < 0) || any(q >= int2(Half)) || Polished[q].w < 0.0) continue;
            const float off = abs(dot(Place(Cam[0], (q * Scale + 0.5) / Size, Hz[q]) - here, N[id].xyz));
            const float w = ((x == 0 || y == 0) ? 2.0 : 1.0) * wide * exp(-off / (0.006 * z + 1.0)) * pow(saturate(dot(Polished[q].xyz, n.xyz)), 24.0);
            sum += Fresh[q] * w; total += w;
        }
    LightOut[id] = sum / total;
}

[numthreads(8, 8, 1)]
void Blur(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0];
    const float z = Hz[id];
    const float4 mid = Fresh[id];
    if (z >= SkyAt) { LightOut[id] = mid; return; }
    const float4 n = N[id];
    const float3 here = Place(c, (id * Scale + 0.5) / Size, z);
    float4 sum = mid * 4.0; float total = 4.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            const int2 q = int2(id) + int2(x, y) * int(BlurStep);
            if (any(q < 0) || any(q >= int2(Half))) continue;
            const float zq = Hz[q];
            if (zq >= SkyAt) continue;
            const float off = abs(dot(Place(c, (q * Scale + 0.5) / Size, zq) - here, n.xyz));
            float w = (x == 0 || y == 0) ? 2.0 : 1.0;
            w *= exp(-off / (0.006 * z + 1.0)) * pow(saturate(dot(N[q].xyz, n.xyz)), lerp(24.0, 3.0, n.w));
            sum += Fresh[q] * w; total += w;
        }
    LightOut[id] = sum / total;
}

// ---------------------------------------------------------------- glow
Texture2D<float3> GlowIn : register(t1);
Texture2D<float3> GlowWide : register(t2);
Texture2D<float> GlowDistance : register(t3);
RWTexture2D<float3> GlowOut : register(u0);

[numthreads(8, 8, 1)]
void GlowDown(uint2 id : SV_DispatchThreadID) {
    uint w, h; GlowOut.GetDimensions(w, h);
    const float2 uv = (id + 0.5) / float2(w, h), d = 0.5 / float2(w, h);
    float3 sum = 0; float total = 0;
    for (uint i = 0; i < 4; ++i) {
        float3 s = GlowIn.SampleLevel(Linear, uv + d * float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1), 0);
        float k = 1.0;
        if (Level == 0) {                                            // only lamps and bright sky, without sparkles
            // White paint in the sun reaches about 4. Strong colors look brighter than they are, so a pink car stays below.
            const float l = lerp(Luma(s), Max3(s), 0.35);
            s *= LightKnown ? smoothstep(4.0, 14.0, l) : smoothstep(4.5, 7.0, l) * 0.5; k = 1.0 / (1.0 + l);
            if (GlowDistance.SampleLevel(Point, uv + d * float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1), 0) >= Far * 0.5) s *= 0.12;
        }
        sum += s * k; total += k;
    }
    GlowOut[id] = min(sum / total, 24.0);
}

[numthreads(8, 8, 1)]
void GlowUp(uint2 id : SV_DispatchThreadID) {
    uint w, h; GlowOut.GetDimensions(w, h);
    uint a, b; GlowWide.GetDimensions(a, b);
    const float2 uv = (id + 0.5) / float2(w, h), d = 1.0 / float2(a, b);
    float3 wide = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) wide += GlowWide.SampleLevel(Linear, uv + d * float2(x, y), 0) * ((2 - abs(x)) * (2 - abs(y)));
    // the plain average keeps its brightness, glow adds up
    GlowOut[id] = GlowIn[id] * 0.5 + wide / 16.0 * (Level == 1 ? 0.5 : 1.0);
}

// Glow and dust never outshine the picture around them by much.
float3 Calm(float3 c, float most) { return c / (1.0 + Luma(c) / most); }

// How bright the whole picture is. It follows slowly, like eyes do.
RWStructuredBuffer<float> MoodOut : register(u0);
StructuredBuffer<float> MoodBefore : register(t2);

[numthreads(1, 1, 1)]
void Mood() {
    uint w, h; GlowIn.GetDimensions(w, h);
    float sum = 0;
    for (uint y = 0; y < h; ++y)
        for (uint x = 0; x < w; ++x) sum += log2(Luma(GlowIn[uint2(x, y)]) + 0.002);
    const float now = exp2(sum / float(w * h));
    MoodOut[0] = Reset ? now : lerp(MoodBefore[0], now, 0.04);
}

// Lamps hang above or around the arena. A white car or the ball on the pitch is bright too, but is no lamp.
float Lamp(Camera c, float2 uv, float2 around) {
    float sum = 0;
    for (uint i = 0; i < 4; ++i) {
        const float2 at = uv + around * float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1);
        const float z = GlowDistance.SampleLevel(Point, at, 0);
        const float3 p = Place(c, at, z) + c.position;
        if (z >= Far * 0.5) sum += 1.0;
        else if (!CameraKnown) sum += saturate(z / 3000.0 - 1.0);
        else sum += max(smoothstep(1400.0, 2000.0, p.z), abs(p.x) > 4300.0 || abs(p.y) > 6100.0);
    }
    return sum * 0.25;
}

// Dust in the air below lamps: every place looks up and collects the lamps it would be lit by.
[numthreads(8, 8, 1)]
void Beams(uint2 id : SV_DispatchThreadID) {
    uint w, h; GlowOut.GetDimensions(w, h);
    const float2 size = float2(w, h), uv = (id + 0.5) / size;
    const Camera c = Cam[0];
    float2 up = float2(0, -1);
    if (CameraKnown) up = float2(c.right.z / c.tanX * size.x, -c.up.z / c.tanY * size.y) / size.y;
    const float upright = saturate(length(up) * 1.5);                // nothing when looking straight up or down
    up = normalize(up + float2(0, -1e-4));
    float3 sum = 0; float total = 0;
    for (int a = -3; a <= 3; ++a) {
        const float s = sin(a * 0.11), k = cos(a * 0.11);
        const float2 way = float2(up.x * k - up.y * s, up.x * s + up.y * k) * float2(size.y / size.x, 1.0);
        const float side = exp(-a * a * 0.22);
        for (uint i = 0; i < 20; ++i) {
            const float t = (i + Noise(id, 0)) / 20.0;
            const float2 at = uv + way * (t * 0.42);
            const float fade = side * (1.0 - t) * (1.0 - t);
            if (all(at == saturate(at))) sum += GlowIn.SampleLevel(Linear, at, 0) * (fade * Lamp(c, at, 1.5 / size));
            total += fade;
        }
    }
    GlowOut[id] = sum / total * upright;
}

// ---------------------------------------------------------------- put it together
Texture2D<float4> NormalHalf : register(t3);
Texture2D<float> DistanceHalf : register(t4);
Texture2D<float4> Light : register(t5);
Texture2D<float4> Mirror : register(t6);
Texture2D<float3> Glow : register(t7);
Texture2D<float3> GlowFar : register(t8);
Texture2D<float3> Beam : register(t9);
Texture2D<float3> Average : register(t10);
StructuredBuffer<float> MoodNow : register(t11);
Texture2D<float4> Shine : register(t12);
Texture2D<float4> Fake : register(t13);
RWTexture2D<float4> Final : register(u0);
RWTexture2D<float3> Keep : register(u0);

// The half size light, taken only from pixels at the same distance.
void Gather(uint2 p, float z, out float4 light, out float4 mirror, out float4 normal) {
    const float2 at = (float2(p) - 0.5 * (Scale - 1)) / Scale;
    const int2 base = int2(floor(at)); const float2 f = at - base;
    light = 0; mirror = 0; normal = 0; float total = 0;
    for (uint i = 0; i < 4; ++i) {
        const int2 o = int2(i & 1, i >> 1), q = clamp(base + o, 0, int2(Half) - 1);
        float w = (o.x ? f.x : 1.0 - f.x) * (o.y ? f.y : 1.0 - f.y) + 0.02;
        w /= 0.002 + abs(DistanceHalf[q] - z) / z;
        light += Light[q] * w; mirror += Mirror[q] * w; normal += NormalHalf[q] * w; total += w;
    }
    light /= total; mirror /= total; normal /= total;
}

// Lamps glow in the dark. In daylight the game's own glow is enough.
float Night() { return clamp(0.08 / max(MoodNow[0], 1e-3), 0.10, 0.8); }
float Dark() { return 1.0 - smoothstep(0.02, 0.10, MoodNow[0]); }                     // 1 in night arenas

// Light from the surroundings on a surface. It may color and lift things, but a night arena stays a night arena.
float3 Bounced(float3 c, float3 paint, float3 light) {
    const float3 more = paint * lerp(Luma(light).xxx, light, 0.8) * (GiStrength * 1.6 / (1.0 + 0.8 * Luma(c)));
    return more / (1.0 + Luma(more) / (0.6 * Luma(c) + 0.006));
}

float3 Relight(float3 c, uint2 p, float2 uv, float z) {
    if (z < SkyAt) {
        const float3 plain = c;
        float4 light, mirror, n;
        Gather(p, z, light, mirror, n);
        // The game's own reflection is the same picture everywhere. It makes room for the real one.
        const float water = Fake[p].a, seen = saturate(mirror.a);
        const float much = min(Shine[p].r * Shine[p].r * ReflectionStrength, 0.9), share = much * seen;
        c *= 1.0 - Fake[p].rgb * (seen * min(ReflectionStrength, 1.0));
        const float3 paint = c / (Max3(c) + 0.12);                   // the surface's own color, without the light on it
        const float shade = lerp(1.0, pow(saturate(light.a), lerp(1.8, 1.2, Dark())), AoStrength);
        // bright places already get plenty of light
        c = c * shade + Bounced(c, paint, light.rgb) * shade;
        // what a surface mirrors takes the place of its own color, so nothing gets brighter as a whole
        c = c * (1.0 - share) + Calm(lerp(mirror.rgb / max(mirror.a, 1e-3) * share, mirror.rgb * much, water), lerp(0.05 + 1.5 * MoodNow[0], 0.15 + 3.0 * MoodNow[0], water));
        c = lerp(c, plain, smoothstep(SkyAt * 0.6, SkyAt, z));
    }
    const float air = (1.0 - exp(-min(z, 12000.0) / 9000.0)) * HazeStrength;
    c += Calm(GlowFar.SampleLevel(Linear, uv, 0) * (air * 0.4 * Night()), 0.02 + 0.5 * MoodNow[0]);
    // dust shows in the dark and in front of far things
    uint w, h; Beam.GetDimensions(w, h);
    const float2 d = 1.2 / float2(w, h);
    float3 dust = 0;
    for (uint i = 0; i < 4; ++i) dust += Beam.SampleLevel(Linear, uv + d * float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1), 0);
    c += Calm(dust * (BeamStrength * 0.25 * saturate(z / 5000.0) * (0.006 + 0.09 * min(MoodNow[0], 0.25))), 0.06 + 0.8 * MoodNow[0]);
    return c;
}

float3 Grade(float3 c, float2 uv, float z) {
    const float before = Luma(c);
    // Bright arenas go down a lot, night arenas stay as they are.
    c *= Exposure * clamp(pow(0.10 / max(MoodNow[0], 1e-3), 0.55), 0.42, lerp(1.05, 1.35, Dark()));
    // A deep sky: everything below cloud white gets darker and richer.
    const float sky = smoothstep(Far * 0.35, Far * 0.9, z);
    const float flatness = (Max3(c) - min(c.r, min(c.g, c.b))) / (Max3(c) + 1e-4);      // 0 in clouds, high in blue sky
    c *= lerp(1.0, lerp(0.85, 0.5, flatness), sky);
    // shape: pull small areas away from their surroundings
    const float around = max(Luma(Average.SampleLevel(Linear, uv, 0)), 1e-3);
    c *= pow(clamp(before / around, 0.4, 2.0), 0.18 * (1.0 - sky));
    // film curve around middle gray, with a soft end in the blacks. Night arenas have a darker middle and less contrast,
    // and never lose more than a third of what the game showed.
    const float m = max(Luma(c), 1e-4), middle = clamp(MoodNow[0] * 1.7, 0.02, 0.17);
    float curved = middle * pow(m / middle, lerp(Contrast, 1.0 + (Contrast - 1.0) * 0.4, Dark())) * (m / (m + 0.024 * middle));
    curved = max(curved, before * 0.7 * Dark());
    c *= curved / m;
    // cool shadows, warm lights
    const float t = saturate(curved / (curved + 0.35));
    c *= lerp(float3(0.88, 0.98, 1.16), float3(1.05, 1.0, 0.92), smoothstep(0.08, 0.7, t));
    // emerald instead of yellow green
    const float green = saturate((c.g - c.b * 1.25) / (c.g + 1e-4)) * saturate((c.g * 1.15 - c.r) / (c.g + 1e-4) * 4.0);
    c.r *= 1.0 - 0.28 * green; c.g *= 1.0 + 0.04 * green;
    const float gray = Luma(c);
    const float vivid = 1.0 - saturate((Max3(c) - min(c.r, min(c.g, c.b))) / (Max3(c) + 1e-4));
    return max(lerp(gray.xxx, c, 1.0 + (Saturation - 1.0) * (0.5 + vivid)), 0.0);
}

float3 Crisp(uint2 p) {
    const float3 m = Picture[p].rgb;
    const float3 a = Picture[uint2(p.x, max(p.y, 1) - 1)].rgb, b = Picture[uint2(p.x, min(p.y + 1, Size.y - 1))].rgb;
    const float3 l = Picture[uint2(max(p.x, 1) - 1, p.y)].rgb, r = Picture[uint2(min(p.x + 1, Size.x - 1), p.y)].rgb;
    const float3 low = min(m, min(min(a, b), min(l, r))), high = max(m, max(max(a, b), max(l, r)));
    const float3 room = sqrt(saturate(min(low, 1.0 - high) / max(high, 1e-3)));
    const float3 k = -room * lerp(0.0, 0.2, Sharpness);
    return saturate((m + (a + b + l + r) * k) / (1.0 + 4.0 * k));
}

[numthreads(8, 8, 1)]
void Compose(uint2 id : SV_DispatchThreadID) {
    const float2 uv = (id + 0.5) / Size;
    const float z = Z[id];
    float3 c = Relight(Expand(ToLinear(Upscaled ? Picture[id].rgb : Crisp(id))), id, uv, z);
    c += Calm(Glow.SampleLevel(Linear, uv, 0) * (BloomStrength * 0.10 * Night()), 0.05 + 1.2 * MoodNow[0]);
    c = lerp(c, Grade(c, uv, z), GradeStrength);
    const float noise = (Noise(id, Frame) - 0.5) / 255.0;            // hides color steps in dark skies
    Final[id] = float4(saturate(ToScreen(Compress(c)) + noise), Picture[id].a);
}

// What the next frame's rays see: this picture with its bounced light, before the film look.
[numthreads(8, 8, 1)]
void Remember(uint2 id : SV_DispatchThreadID) {
    const float z = DistanceHalf[id];
    float3 c = GlowIn[id];
    if (z < SkyAt) {
        const float4 light = Light[id];
        const float3 paint = c / (Max3(c) + 0.12);
        c = c * lerp(1.0, pow(saturate(light.a), 1.8), AoStrength) + Bounced(c, paint, min(light.rgb, 6.0));
    }
    Keep[id] = min(c, 24.0);
}

// ---------------------------------------------------------------- from the small picture to the whole window
// Every picture is moved by another part of a pixel. Over several pictures each pixel of the window gets its own sample,
// and what moved is followed back to where it was.
Texture2D<float4> BigBefore : register(t4);  // the last finished picture. a: how much it already knows

float3 ToYcc(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 FromYcc(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Sharper than the plain mix of four pixels, so moving pictures don't get blurry.
float4 Sharp(Texture2D<float4> image, float2 uv, float2 size) {
    const float2 at = uv * size, mid = floor(at - 0.5) + 0.5, f = at - mid;
    const float2 a = f * (-0.5 + f * (1.0 - 0.5 * f)), b = 1.0 + f * f * (-2.5 + 1.5 * f), c = f * (0.5 + f * (2.0 - 1.5 * f)), d = f * f * (-0.5 + 0.5 * f);
    const float2 bc = b + c, low = (mid - 1.0) / size, centre = (mid + c / bc) / size, high = (mid + 2.0) / size;
    float4 sum = image.SampleLevel(Linear, centre, 0) * (bc.x * bc.y);
    sum += image.SampleLevel(Linear, float2(centre.x, low.y), 0) * (bc.x * a.y) + image.SampleLevel(Linear, float2(low.x, centre.y), 0) * (a.x * bc.y);
    sum += image.SampleLevel(Linear, float2(high.x, centre.y), 0) * (d.x * bc.y) + image.SampleLevel(Linear, float2(centre.x, high.y), 0) * (bc.x * d.y);
    return sum / (bc.x * bc.y + bc.x * a.y + a.x * bc.y + d.x * bc.y + bc.x * d.y);
}

// For FSR 3: how far everything moved since the last picture, as a part of the picture and without the small shift of the upscaling.
RWTexture2D<float2> MotionOut : register(u0);
[numthreads(8, 8, 1)]
void Motion(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0], old = Cam[1];
    const float2 uv = (id + 0.5) / Size; const float z = Z[id];
    float3 was = Project(old, Place(c, uv, z) + (z < Far * 0.99 ? c.position - old.position : 0.0));
    was.xy -= old.shift * float2(0.5, -0.5);
    const float4 moved = Moved ? Moves[id] : 0.0;
    if (moved.w > 0.5) was = moved.xyz;
    MotionOut[id] = was.z > 1.0 ? was.xy - (uv - c.shift * float2(0.5, -0.5)) : 0.0;
}

[numthreads(8, 8, 1)]
void Upscale(uint2 id : SV_DispatchThreadID) {
    const Camera c = Cam[0], old = Cam[1];
    const float2 uv = (id + 0.5) / Out, move = c.shift * float2(0.5, -0.5), at = (uv + move) * Size;
    const int2 mid = int2(floor(at)), most = int2(Size) - 1;
    const float ratio = float(Out.x) / Size.x;
    float3 sum = 0, mean = 0, square = 0, low = 1e9, high = -1e9; float total = 0, near = 0, close = 1e9; int2 front = clamp(mid, 0, most);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            const int2 q = clamp(mid + int2(x, y), 0, most);
            const float3 v = ToYcc(Picture[q].rgb);
            const float2 d = mid + int2(x, y) + 0.5 - at; const float far = dot(d, d);
            const float w = exp(-2.3 * far);
            sum += v * w; total += w; near = max(near, exp(-1.1 * far * ratio * ratio));
            mean += v; square += v * v; low = min(low, v); high = max(high, v);
            if (Z[q] < close) { close = Z[q]; front = q; }              // edges move with what is in front
        }
    sum /= total; mean /= 9.0;
    const float3 spread = sqrt(max(square / 9.0 - mean * mean, 0.0));

    const float2 there = (front + 0.5) / Size;
    float3 was = Project(old, Place(c, there, close) + (close < Far * 0.99 ? c.position - old.position : 0.0));
    was.xy -= old.shift * float2(0.5, -0.5);
    const float4 moved = Moved ? Moves[front] : 0.0;
    if (moved.w > 0.5) was = moved.xyz;
    const float2 way = was.xy - (there - move), from = uv + way;
    const float speed = length(way * Out);

    float known = 0; float3 past = sum;
    if (!Reset && all(from == saturate(from))) {
        // Was it hidden in the last picture? Then there is nothing to go on with.
        const float4 before = OldZ.GatherRed(Linear, from + old.shift * float2(0.5, -0.5));
        const float off = min(min(abs(before.x - was.z), abs(before.y - was.z)), min(abs(before.z - was.z), abs(before.w - was.z)));
        if (off < 0.05 * was.z + 6.0 || close >= Far * 0.99) {
            const float4 b = Sharp(BigBefore, from, Out);
            known = BigBefore.SampleLevel(Linear, from, 0).a * 32.0;
            past = ToYcc(saturate(b.rgb));
            // Standing pictures keep fine lines that only some of the pictures show. Moving ones must not leave trails.
            const float slack = lerp(3.0, 1.1, saturate(speed * 1.5));
            const float3 a = max(mean - spread * slack, low - (high - low) * (slack - 1.0) * 0.5), e = min(mean + spread * slack, high + (high - low) * (slack - 1.0) * 0.5);
            const float3 held = clamp(past, min(a, sum), max(e, sum));
            known *= lerp(0.5, 1.0, saturate(1.0 - Luma(abs(held - past)) * 8.0));
            past = held;
        }
    }
    const float weight = max(near, 0.04), full = lerp(12.0, 7.0, saturate(speed / 12.0));
    const float3 now = lerp(past, sum, saturate(weight / (min(known, full) + weight)));
    Final[id] = float4(saturate(FromYcc(now)), min(known + weight, full) / 32.0);
}

// The last step: a crisp picture in the window's own format.
[numthreads(8, 8, 1)]
void Finish(uint2 id : SV_DispatchThreadID) { Final[id] = float4(Crisp(id), 1); }
