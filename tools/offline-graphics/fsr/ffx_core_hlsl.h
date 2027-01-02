// The Direct3D side of AMD's FidelityFX helpers, written for RocketSwap: AMD's own files in the amd folder
// only need these few functions, and they stay unchanged. Everything runs as shader model 5.0 with full precision.
#define FFX_SELECT(cond, a, b) ((cond) ? (a) : (b))
#define FFX_GROUPSHARED groupshared
#define FFX_GROUP_MEMORY_BARRIER GroupMemoryBarrierWithGroupSync()
#define FFX_STATIC static
#define FFX_UNROLL [unroll]
#define FFX_GREATER_THAN(x, y) ((x) > (y))
#define FFX_GREATER_THAN_EQUAL(x, y) ((x) >= (y))
#define FFX_LESS_THAN(x, y) ((x) < (y))
#define FFX_LESS_THAN_EQUAL(x, y) ((x) <= (y))
#define FFX_EQUAL(x, y) ((x) == (y))
#define FFX_NOT_EQUAL(x, y) ((x) != (y))
#define FFX_BROADCAST_FLOAT32(x) FfxFloat32(x)
#define FFX_BROADCAST_FLOAT32X2(x) FfxFloat32(x).xx
#define FFX_BROADCAST_FLOAT32X3(x) FfxFloat32(x).xxx
#define FFX_BROADCAST_FLOAT32X4(x) FfxFloat32(x).xxxx

#define ffxAsFloat asfloat
#define ffxAsUInt32 asuint
#define ffxSaturate saturate
#define ffxLerp lerp
#define ffxFract frac
#define ffxReciprocal rcp
#define ffxMax3(x, y, z) max(x, max(y, z))
#define ffxMin3(x, y, z) min(x, min(y, z))

FfxFloat32x2 ffxBroadcast2(FfxFloat32 v) { return v.xx; }
FfxFloat32x3 ffxBroadcast3(FfxFloat32 v) { return v.xxx; }
FfxFloat32x4 ffxBroadcast4(FfxFloat32 v) { return v.xxxx; }
FfxUInt32x2 ffxBroadcast2(FfxUInt32 v) { return v.xx; }
FfxUInt32x3 ffxBroadcast3(FfxUInt32 v) { return v.xxx; }
FfxUInt32x4 ffxBroadcast4(FfxUInt32 v) { return v.xxxx; }
FfxUInt32 ffxPackHalf2x16(FfxFloat32x2 v) { return f32tof16(v.x) | (f32tof16(v.y) << 16); }
FfxUInt32 ffxBitfieldExtract(FfxUInt32 v, FfxUInt32 off, FfxUInt32 bits) { return (v >> off) & ((1u << bits) - 1); }
FfxUInt32 ffxBitfieldInsertMask(FfxUInt32 v, FfxUInt32 ins, FfxUInt32 bits) { const FfxUInt32 mask = (1u << bits) - 1; return (ins & mask) | (v & ~mask); }
FfxUInt32 ffxAShrSU1(FfxUInt32 a, FfxUInt32 b) { return FfxUInt32(FfxInt32(a) >> FfxInt32(b)); }
