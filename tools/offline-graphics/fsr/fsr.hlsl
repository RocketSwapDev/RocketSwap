// AMD FidelityFX Super Resolution 3 (only its upscaler, no generated frames) for the Direct3D 11 game.
// All the real work is in AMD's files in the amd folder (MIT license, see amd/LICENSE.txt). This one tells them where
// everything is. Each pass is compiled on its own with PASS set.
//
// The picture is finished already, so it is display colors and not light. It is mixed that way, which keeps edges smooth,
// and only its brightness is worked out from linear colors, as AMD asks for.
#define FFX_GPU 1
#define FFX_HLSL 1
#define FFX_HLSL_SM 50
#define FFX_HALF 0
#define FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH 1
#define FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS 1
#define FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT 0
#define FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING 1
#define FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE 2
#define FFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE 2

#define PASS_PREPARE 0
#define PASS_FARTHEST 1
#define PASS_CHANGES 2
#define PASS_SHADING 3
#define PASS_REACTIVITY 4
#define PASS_INSTABILITY 5
#define PASS_ACCUMULATE 6
#define PASS_SHARPEN 7

// Harmless in AMD's files: reused counter names, mixed signs, unrolled loops, whole number halves and
// samples that stay empty when there is no last picture.
#pragma warning(disable : 3078 3203 3550 3556 4000)
#include "ffx_core.h"

cbuffer Fsr : register(b0) {
    int2 iRenderSize, iPreviousFrameRenderSize, iUpscaleSize, iPreviousFrameUpscaleSize;
    float4 fDeviceToViewDepth;
    float2 fJitter, fPreviousFrameJitter, fDownscaleFactor;
    float fJitterSequenceLength, fFrameIndex;
    float fNear, fSharpness; float2 fSpare;
};
SamplerState Smooth : register(s0);

int2 RenderSize() { return iRenderSize; }
int2 MaxRenderSize() { return iRenderSize; }
int2 PreviousFrameRenderSize() { return iPreviousFrameRenderSize; }
int2 UpscaleSize() { return iUpscaleSize; }
int2 MaxUpscaleSize() { return iUpscaleSize; }
int2 PreviousFrameUpscaleSize() { return iPreviousFrameUpscaleSize; }
float2 Jitter() { return fJitter; }
float2 PreviousFrameJitter() { return fPreviousFrameJitter; }
float4 DeviceToViewSpaceTransformFactors() { return fDeviceToViewDepth; }
float2 DownscaleFactor() { return fDownscaleFactor; }
float JitterSequenceLength() { return fJitterSequenceLength; }
float FrameIndex() { return fFrameIndex; }
float ViewSpaceToMetersFactor() { return 0.01; }       // the game counts in centimeters
// AMD's defaults
float DeltaPreExposure() { return 1.0; }
float Exposure() { return 1.0; }
float VelocityFactor() { return 1.0; }
float AccumulationAddedPerFrame() { return 1.0 / 3.0; }
float MinDisocclusionAccumulation() { return -1.0 / 3.0; }

float SampleLanczos2Weight(float x) { return 0.0; }    // AMD's table. The approximation picked above doesn't read it.
int2 SizeOf(Texture2D<float> image) { uint w, h; image.GetDimensions(w, h); return int2(w, h); }

#if PASS == PASS_PREPARE
Texture2D<float4> Color : register(t0);
Texture2D<float> Distance : register(t1);
Texture2D<float2> Motion : register(t2);
RWTexture2D<float2> MotionOut : register(u0);
RWTexture2D<float> DepthOut : register(u1);
RWTexture2D<uint> BeforeOut : register(u2);
RWTexture2D<float> FarthestOut : register(u3);
RWTexture2D<float> LumaOut : register(u4);
float LoadInputDepth(int2 p) { return fNear / max(Distance[p], fNear); }
float2 LoadInputMotionVector(int2 p) { return Motion[p]; }
float3 LoadInputColor(int2 p) { const float3 c = saturate(Color[p].rgb); return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c)); }
void StoreDilatedMotionVector(int2 p, float2 v) { MotionOut[p] = v; }
void StoreDilatedDepth(int2 p, float v) { DepthOut[p] = v; }
void StoreReconstructedDepth(int2 p, float v) { InterlockedMax(BeforeOut[p], asuint(v)); }
void StoreFarthestDepth(int2 p, float v) { FarthestOut[p] = v; }
void StoreCurrentLuma(int2 p, float v) { LumaOut[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_sample.h"
#include "fsr3upscaler/ffx_fsr3upscaler_prepare_inputs.h"
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) { if (all(int2(id) < iRenderSize)) PrepareInputs(int2(id)); }

#elif PASS == PASS_FARTHEST || PASS == PASS_CHANGES
uint MipCount() { return 99; }                          // never the last one: no automatic exposure
uint NumWorkGroups() { return 1; }
uint2 WorkGroupOffset() { return 0; }
#define SPD_IncreaseAtomicCounter(counter)
void SPD_ResetAtomicCounter() {}
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#if PASS == PASS_FARTHEST
Texture2D<float> Farthest : register(t0);
Texture2D<float> Luma : register(t1);
RWTexture2D<float> FarthestOut : register(u0);
float LoadFarthestDepth(int2 p) { return Farthest[p]; }
float LoadCurrentLuma(int2 p) { return Luma[p]; }
void StoreFarthestDepthMip1(int2 p, float v) { FarthestOut[p] = v; }
float DeltaTime() { return 0.0; }
float4 LoadFrameInfo() { return 0.0; }
void StoreFrameInfo(float4 v) {}
float2 RWLoadPyramid(int2 p, uint level) { return 0.0; }
void StorePyramid(int2 p, float2 v, uint level) {}
#include "fsr3upscaler/ffx_fsr3upscaler_luma_pyramid.h"
[numthreads(4, 4, 1)]
void Main(uint3 group : SV_GroupID, uint index : SV_GroupIndex) { ComputeAutoExposure(group, index); }
#else
Texture2D<float> Luma : register(t0);
Texture2D<float> LumaBefore : register(t1);
Texture2D<float2> Motion : register(t2);
RWTexture2D<float2> Level0 : register(u0);
RWTexture2D<float2> Level1 : register(u1);
RWTexture2D<float2> Level2 : register(u2);
float LoadCurrentLuma(int2 p) { return Luma[p]; }
float LoadPreviousLuma(int2 p) { return LumaBefore[p]; }
float2 LoadDilatedMotionVector(int2 p) { return Motion[p]; }
float2 RWLoadPyramid(int2 p, uint level) { return 0.0; }
void StorePyramid(int2 p, float2 v, uint level) { if (level == 0) Level0[p] = v; else if (level == 1) Level1[p] = v; else Level2[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_shading_change_pyramid.h"
[numthreads(4, 4, 1)]
void Main(uint3 group : SV_GroupID, uint index : SV_GroupIndex) { ComputeShadingChangePyramid(group, index); }
#endif

#elif PASS == PASS_SHADING
Texture2D<float2> Levels : register(t0);
RWTexture2D<unorm float> ShadingOut : register(u0);
int2 GetSPDMipDimensions(uint level) { uint w, h, n; Levels.GetDimensions(level, w, h, n); return int2(w, h); }
float2 SampleSPDMipLevel(float2 uv, uint level) { return Levels.SampleLevel(Smooth, uv, level); }
void StoreShadingChange(int2 p, float v) { ShadingOut[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_shading_change.h"
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) { ShadingChange(int2(id)); }

#elif PASS == PASS_REACTIVITY
Texture2D<uint> Before : register(t0);
Texture2D<float2> Motion : register(t1);
Texture2D<float> Depth : register(t2);
Texture2D<float> KnownBefore : register(t3);
Texture2D<float> Shading : register(t4);
Texture2D<float> Luma : register(t5);
RWTexture2D<unorm float> KnownOut : register(u0);
RWTexture2D<unorm float4> MasksOut : register(u1);
RWTexture2D<float> LocksOut : register(u2);
float LoadReconstructedPrevDepth(int2 p) { return asfloat(Before[p]); }
float2 LoadDilatedMotionVector(int2 p) { return Motion[p]; }
float LoadDilatedDepth(int2 p) { return Depth[p]; }
float SampleAccumulation(float2 uv) { return KnownBefore.SampleLevel(Smooth, uv, 0); }
float SampleShadingChange(float2 uv) { return Shading.SampleLevel(Smooth, uv, 0); }
float LoadCurrentLuma(int2 p) { return Luma[p]; }
float LoadReactiveMask(int2 p) { return 0.0; }
int2 GetTransparencyAndCompositionMaskResourceDimensions() { return iRenderSize; }
float SampleTransparencyAndCompositionMask(float2 uv) { return 0.0; }
void StoreAccumulation(int2 p, float v) { KnownOut[p] = v; }
void StoreDilatedReactiveMasks(int2 p, float4 v) { MasksOut[p] = v; }
void StoreNewLocks(int2 p, float v) { LocksOut[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_sample.h"
#include "fsr3upscaler/ffx_fsr3upscaler_prepare_reactivity.h"
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) { if (all(int2(id) < iRenderSize)) PrepareReactivity(int2(id)); }

#elif PASS == PASS_INSTABILITY
Texture2D<float2> Motion : register(t0);
Texture2D<float4> Masks : register(t1);
Texture2D<float> Luma : register(t2);
Texture2D<float4> HistoryBefore : register(t3);
Texture2D<float> Farthest : register(t4);
RWTexture2D<float4> HistoryOut : register(u0);
RWTexture2D<float> InstabilityOut : register(u1);
float2 LoadDilatedMotionVector(int2 p) { return Motion[p]; }
float4 SampleDilatedReactiveMasks(float2 uv) { return Masks.SampleLevel(Smooth, uv, 0); }
float SampleCurrentLuma(float2 uv) { return Luma.SampleLevel(Smooth, uv, 0); }
float4 SampleLumaHistory(float2 uv) { return HistoryBefore.SampleLevel(Smooth, uv, 0); }
int2 GetFarthestDepthMip1ResourceDimensions() { return SizeOf(Farthest); }
float SampleFarthestDepthMip1(float2 uv) { return Farthest.SampleLevel(Smooth, uv, 0); }
void StoreLumaHistory(int2 p, float4 v) { HistoryOut[p] = v; }
void StoreLumaInstability(int2 p, float v) { InstabilityOut[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_luma_instability.h"
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) { if (all(int2(id) < iRenderSize)) LumaInstability(int2(id)); }

#elif PASS == PASS_ACCUMULATE
Texture2D<float4> Color : register(t0);
Texture2D<float2> Motion : register(t1);
Texture2D<float4> History : register(t2);
Texture2D<float4> Masks : register(t3);
Texture2D<float> Farthest : register(t4);
Texture2D<float> Instability : register(t5);
RWTexture2D<float4> HistoryOut : register(u0);
RWTexture2D<float> Locks : register(u1);
float3 LoadInputColor(int2 p) { return Color[p].rgb; }
float2 LoadDilatedMotionVector(int2 p) { return Motion[p]; }
float4 LoadHistory(int2 p) { return History[p]; }
float4 SampleDilatedReactiveMasks(float2 uv) { return Masks.SampleLevel(Smooth, uv, 0); }
int2 GetFarthestDepthMip1ResourceDimensions() { return SizeOf(Farthest); }
float SampleFarthestDepthMip1(float2 uv) { return Farthest.SampleLevel(Smooth, uv, 0); }
float SampleLumaInstability(float2 uv) { return Instability.SampleLevel(Smooth, uv, 0); }
float LoadRwNewLocks(int2 p) { return Locks[p]; }
void StoreNewLocks(int2 p, float v) { Locks[p] = v; }
void StoreInternalColorAndWeight(int2 p, float4 v) { HistoryOut[p] = v; }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_sample.h"
#include "fsr3upscaler/ffx_fsr3upscaler_upsample.h"
#include "fsr3upscaler/ffx_fsr3upscaler_reproject.h"
#include "fsr3upscaler/ffx_fsr3upscaler_accumulate.h"
// The same steps as AMD's Accumulate(pixel). This older compiler only takes them when both start out as zero.
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) {
    if (any(int2(id) >= iUpscaleSize)) return;
    AccumulationPassCommonParams params = (AccumulationPassCommonParams)0;
    AccumulationPassData data = (AccumulationPassData)0;
    InitPassData(int2(id), params, data);
    if (params.bIsExistingSample && !params.bIsNewSample) ReprojectHistoryColor(params, data);
    UpdateLockStatus(params, data);
    ComputeBaseAccumulationWeight(params, data);
    ComputeUpsampledColorAndWeight(params, data);
    RectifyHistory(params, data);
    Accumulate(params, data);
    StoreInternalColorAndWeight(int2(id), float4(max(data.fHistoryColor, 0.0), data.fLock));
    StoreNewLocks(int2(id), 0);
}

#elif PASS == PASS_SHARPEN
Texture2D<float4> Picture : register(t0);
RWTexture2D<unorm float4> Window : register(u0);
float4 LoadRCAS_Input(int2 p) { return saturate(Picture[clamp(p, 0, iUpscaleSize - 1)]); }
void StoreUpscaledOutput(int2 p, float3 v) { Window[p] = float4(saturate(v), 1.0); }
uint4 RCASConfig() { return uint4(asuint(fSharpness), 0, 0, 0); }
#include "fsr3upscaler/ffx_fsr3upscaler_common.h"
#include "fsr3upscaler/ffx_fsr3upscaler_rcas.h"
[numthreads(8, 8, 1)]
void Main(uint2 id : SV_DispatchThreadID) { if (all(int2(id) < iUpscaleSize)) CurrFilter(id); }
#endif
