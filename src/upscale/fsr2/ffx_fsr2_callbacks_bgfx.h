// FSR 2 resource and constant access for bgfx compute shaders: NUE's replacement of AMD's ffx_fsr2_callbacks_hlsl.h (FidelityFX FSR 2.2.1). The callback
// functions keep AMD's names and bodies so the pass headers in ffx/ compile unchanged; what differs is how resources and constants are declared:
//   * every SRV is a bgfx sampler (SAMPLER2D / USAMPLER2D at stage FSR2_BIND_SRV_*): bgfx::setTexture binds it with the sampler flags of the pass (point
//     or linear, clamp), Load = texelFetch, SampleLevel = texture2DLod. One stage per resource: a pass binds at most 16.
//   * every UAV is a bgfx image (IMAGE2D_RW at stage FSR2_BIND_UAV_*), bound with bgfx::setImage; SRV and UAV stages of one pass never collide.
//   * the constant buffers are bgfx uniforms (vec4 arrays): u_fsr2[8] = cbFSR2, u_fsr2_pass[2] = cbSPD or cbRCAS. Integers travel as floats (exact for
//     sizes and counters below 2^24) and RCAS's uint config as the float it encodes.
// The sources of this module are HLSL for every target that FSR 2 supports here: bgfx's shaderc compiles DXBC/DXIL from HLSL, SPIR-V through glslang's HLSL
// front end and Metal from that SPIR-V. OpenGL / GLES are not targets of FSR 2 in NUE.
//
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. (the parts of ffx_fsr2_callbacks_hlsl.h kept here)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#ifndef NUE_FFX_FSR2_CALLBACKS_BGFX_H
#define NUE_FFX_FSR2_CALLBACKS_BGFX_H

#include "ffx_fsr2_resources.h"
#include "ffx_core.h"

// ---- constants (cbFSR2): see fsr2.cpp, which fills them in this order
uniform vec4 u_fsr2[8];
uniform vec4 u_fsr2_pass[2];

FfxInt32x2 RenderSize() { return FfxInt32x2(u_fsr2[0].xy); }
FfxInt32x2 MaxRenderSize() { return FfxInt32x2(u_fsr2[0].zw); }
FfxInt32x2 DisplaySize() { return FfxInt32x2(u_fsr2[1].xy); }
FfxInt32x2 InputColorResourceDimensions() { return FfxInt32x2(u_fsr2[1].zw); }
FfxInt32x2 LumaMipDimensions() { return FfxInt32x2(u_fsr2[2].xy); }
FfxInt32 LumaMipLevelToUse() { return FfxInt32(u_fsr2[2].z); }
FfxInt32 FrameIndex() { return FfxInt32(u_fsr2[2].w); }
FfxFloat32x4 DeviceToViewSpaceTransformFactors() { return u_fsr2[3]; }
FfxFloat32x2 Jitter() { return u_fsr2[4].xy; }
FfxFloat32x2 MotionVectorScale() { return u_fsr2[4].zw; }
FfxFloat32x2 DownscaleFactor() { return u_fsr2[5].xy; }
FfxFloat32x2 MotionVectorJitterCancellation() { return u_fsr2[5].zw; }
FfxFloat32 PreExposure() { return u_fsr2[6].x; }
FfxFloat32 PreviousFramePreExposure() { return u_fsr2[6].y; }
FfxFloat32 TanHalfFoV() { return u_fsr2[6].z; }
FfxFloat32 JitterSequenceLength() { return u_fsr2[6].w; }
FfxFloat32 DeltaTime() { return u_fsr2[7].x; }
FfxFloat32 DynamicResChangeFactor() { return u_fsr2[7].y; }
FfxFloat32 ViewSpaceToMetersFactor() { return u_fsr2[7].z; }

// ---- SRVs (bgfx samplers)
#if defined FSR2_BIND_SRV_INPUT_COLOR
SAMPLER2D(r_input_color_jittered, FSR2_BIND_SRV_INPUT_COLOR);
FfxFloat32x3 LoadInputColor(FfxUInt32x2 iPxPos) { return texelFetch(r_input_color_jittered, FfxInt32x2(iPxPos), 0).rgb; }
FfxFloat32x3 SampleInputColor(FfxFloat32x2 fUV) { return texture2DLod(r_input_color_jittered, fUV, 0.0).rgb; }
#endif
#if defined FSR2_BIND_SRV_INPUT_MOTION_VECTORS
SAMPLER2D(r_input_motion_vectors, FSR2_BIND_SRV_INPUT_MOTION_VECTORS);
FfxFloat32x2 LoadInputMotionVector(FfxUInt32x2 iPxDilatedMotionVectorPos)
{
    FfxFloat32x2 fSrcMotionVector = texelFetch(r_input_motion_vectors, FfxInt32x2(iPxDilatedMotionVectorPos), 0).xy;
    FfxFloat32x2 fUvMotionVector = fSrcMotionVector * MotionVectorScale();
#if FFX_FSR2_OPTION_JITTERED_MOTION_VECTORS
    fUvMotionVector -= MotionVectorJitterCancellation();
#endif
    return fUvMotionVector;
}
#endif
#if defined FSR2_BIND_SRV_INPUT_DEPTH
SAMPLER2D(r_input_depth, FSR2_BIND_SRV_INPUT_DEPTH);
FfxFloat32 LoadInputDepth(FfxUInt32x2 iPxPos) { return texelFetch(r_input_depth, FfxInt32x2(iPxPos), 0).x; }
FfxFloat32 SampleInputDepth(FfxFloat32x2 fUV) { return texture2DLod(r_input_depth, fUV, 0.0).x; }
#endif
#if defined FSR2_BIND_SRV_INPUT_EXPOSURE
SAMPLER2D(r_input_exposure, FSR2_BIND_SRV_INPUT_EXPOSURE);
FfxFloat32 Exposure()
{
    FfxFloat32 exposure = texelFetch(r_input_exposure, FfxInt32x2(0, 0), 0).x;
    if (exposure == 0.0f) exposure = 1.0f;
    return exposure;
}
#endif
#if defined FSR2_BIND_SRV_AUTO_EXPOSURE
SAMPLER2D(r_auto_exposure, FSR2_BIND_SRV_AUTO_EXPOSURE);
FfxFloat32 AutoExposure()
{
    FfxFloat32 exposure = texelFetch(r_auto_exposure, FfxInt32x2(0, 0), 0).x;
    if (exposure == 0.0f) exposure = 1.0f;
    return exposure;
}
#endif
#if defined FSR2_BIND_SRV_REACTIVE_MASK
SAMPLER2D(r_reactive_mask, FSR2_BIND_SRV_REACTIVE_MASK);
FfxFloat32 LoadReactiveMask(FfxUInt32x2 iPxPos) { return texelFetch(r_reactive_mask, FfxInt32x2(iPxPos), 0).x; }
#endif
#if defined FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK
SAMPLER2D(r_transparency_and_composition_mask, FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK);
FfxFloat32 LoadTransparencyAndCompositionMask(FfxUInt32x2 iPxPos) { return texelFetch(r_transparency_and_composition_mask, FfxInt32x2(iPxPos), 0).x; }
#endif
#if defined FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH
USAMPLER2D(r_reconstructed_previous_nearest_depth, FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH);
FfxFloat32 LoadReconstructedPrevDepth(FfxUInt32x2 iPxPos) { return asfloat(texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(iPxPos), 0).x); }
#endif
#if defined FSR2_BIND_SRV_DILATED_MOTION_VECTORS
SAMPLER2D(r_dilated_motion_vectors, FSR2_BIND_SRV_DILATED_MOTION_VECTORS);
FfxFloat32x2 LoadDilatedMotionVector(FfxUInt32x2 iPxInput) { return texelFetch(r_dilated_motion_vectors, FfxInt32x2(iPxInput), 0).xy; }
#endif
#if defined FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS
SAMPLER2D(r_previous_dilated_motion_vectors, FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS);
FfxFloat32x2 LoadPreviousDilatedMotionVector(FfxUInt32x2 iPxInput) { return texelFetch(r_previous_dilated_motion_vectors, FfxInt32x2(iPxInput), 0).xy; }
FfxFloat32x2 SamplePreviousDilatedMotionVector(FfxFloat32x2 uv) { return texture2DLod(r_previous_dilated_motion_vectors, uv, 0.0).xy; }
#endif
#if defined FSR2_BIND_SRV_DILATED_DEPTH
SAMPLER2D(r_dilatedDepth, FSR2_BIND_SRV_DILATED_DEPTH);
FfxFloat32 LoadDilatedDepth(FfxUInt32x2 iPxInput) { return texelFetch(r_dilatedDepth, FfxInt32x2(iPxInput), 0).x; }
#endif
#if defined FSR2_BIND_SRV_INTERNAL_UPSCALED
SAMPLER2D(r_internal_upscaled_color, FSR2_BIND_SRV_INTERNAL_UPSCALED);
FfxFloat32x4 LoadHistory(FfxUInt32x2 iPxHistory) { return texelFetch(r_internal_upscaled_color, FfxInt32x2(iPxHistory), 0); }
#endif
#if defined FSR2_BIND_SRV_LOCK_STATUS
SAMPLER2D(r_lock_status, FSR2_BIND_SRV_LOCK_STATUS);
FfxFloat32x2 LoadLockStatus(FfxUInt32x2 iPxPos) { return texelFetch(r_lock_status, FfxInt32x2(iPxPos), 0).xy; }
FfxFloat32x2 SampleLockStatus(FfxFloat32x2 fUV) { return texture2DLod(r_lock_status, fUV, 0.0).xy; }
#endif
#if defined FSR2_BIND_SRV_LOCK_INPUT_LUMA
SAMPLER2D(r_lock_input_luma, FSR2_BIND_SRV_LOCK_INPUT_LUMA);
FfxFloat32 LoadLockInputLuma(FfxUInt32x2 iPxPos) { return texelFetch(r_lock_input_luma, FfxInt32x2(iPxPos), 0).x; }
#endif
#if defined FSR2_BIND_SRV_NEW_LOCKS
SAMPLER2D(r_new_locks, FSR2_BIND_SRV_NEW_LOCKS);
FfxFloat32 LoadNewLocks(FfxUInt32x2 iPxPos) { return texelFetch(r_new_locks, FfxInt32x2(iPxPos), 0).x; }
#endif
#if defined FSR2_BIND_SRV_PREPARED_INPUT_COLOR
SAMPLER2D(r_prepared_input_color, FSR2_BIND_SRV_PREPARED_INPUT_COLOR);
FfxFloat32x3 LoadPreparedInputColor(FfxUInt32x2 iPxPos) { return texelFetch(r_prepared_input_color, FfxInt32x2(iPxPos), 0).xyz; }
FfxFloat32 SampleDepthClip(FfxFloat32x2 fUV) { return texture2DLod(r_prepared_input_color, fUV, 0.0).w; }
#endif
#if defined FSR2_BIND_SRV_LUMA_HISTORY
SAMPLER2D(r_luma_history, FSR2_BIND_SRV_LUMA_HISTORY);
FfxFloat32x4 SampleLumaHistory(FfxFloat32x2 fUV) { return texture2DLod(r_luma_history, fUV, 0.0); }
#endif
#if defined FSR2_BIND_SRV_RCAS_INPUT
SAMPLER2D(r_rcas_input, FSR2_BIND_SRV_RCAS_INPUT);
float4 LoadRCAS_Input(FfxInt32x2 iPxPos) { return texelFetch(r_rcas_input, iPxPos, 0); }
#endif
#if defined FSR2_BIND_SRV_LANCZOS_LUT
SAMPLER2D(r_lanczos_lut, FSR2_BIND_SRV_LANCZOS_LUT);
#endif
FfxFloat32 SampleLanczos2Weight(FfxFloat32 x)
{
#if defined FSR2_BIND_SRV_LANCZOS_LUT
    return texture2DLod(r_lanczos_lut, FfxFloat32x2(x / 2, 0.5f), 0.0).x;
#else
    return 0.f;
#endif
}
#if defined FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS
SAMPLER2D(r_imgMips, FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS);
FfxFloat32 LoadMipLuma(FfxUInt32x2 iPxPos, FfxUInt32 mipLevel) { return texelFetch(r_imgMips, FfxInt32x2(iPxPos), FfxInt32(mipLevel)).x; }
FfxFloat32 SampleMipLuma(FfxFloat32x2 fUV, FfxUInt32 mipLevel) { return texture2DLod(r_imgMips, fUV, FfxFloat32(mipLevel)).x; }
#endif
#if defined FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT
SAMPLER2D(r_upsample_maximum_bias_lut, FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT);
FfxFloat32 SampleUpsampleMaximumBias(FfxFloat32x2 uv)
{
    // Stored as a SNORM, so make sure to multiply by 2 to retrieve the actual expected range.
    return FfxFloat32(2.0) * texture2DLod(r_upsample_maximum_bias_lut, abs(uv) * 2.0, 0.0).x;
}
#endif
#if defined FSR2_BIND_SRV_DILATED_REACTIVE_MASKS
SAMPLER2D(r_dilated_reactive_masks, FSR2_BIND_SRV_DILATED_REACTIVE_MASKS);
FfxFloat32x2 SampleDilatedReactiveMasks(FfxFloat32x2 fUV) { return texture2DLod(r_dilated_reactive_masks, fUV, 0.0).xy; }
FfxFloat32x2 LoadDilatedReactiveMasks(FFX_PARAMETER_IN FfxUInt32x2 iPxPos) { return texelFetch(r_dilated_reactive_masks, FfxInt32x2(iPxPos), 0).xy; }
#endif

// ---- UAVs (bgfx images)
#if defined FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH
IMAGE2D_RW(rw_reconstructed_previous_nearest_depth, r32ui, FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH);
void StoreReconstructedDepth(FfxUInt32x2 iPxSample, FfxFloat32 fDepth)
{
    FfxUInt32 uDepth = asuint(fDepth);
#if FFX_FSR2_OPTION_INVERTED_DEPTH
    InterlockedMax(rw_reconstructed_previous_nearest_depth[iPxSample], uDepth);
#else
    InterlockedMin(rw_reconstructed_previous_nearest_depth[iPxSample], uDepth);   // min for standard, max for inverted depth
#endif
}
void SetReconstructedDepth(FfxUInt32x2 iPxSample, const FfxUInt32 uValue) { rw_reconstructed_previous_nearest_depth[iPxSample] = uValue; }
#endif
#if defined FSR2_BIND_UAV_DILATED_MOTION_VECTORS
IMAGE2D_RW(rw_dilated_motion_vectors, rg16f, FSR2_BIND_UAV_DILATED_MOTION_VECTORS);
void StoreDilatedMotionVector(FFX_PARAMETER_IN FfxUInt32x2 iPxPos, FFX_PARAMETER_IN FfxFloat32x2 fMotionVector) { rw_dilated_motion_vectors[iPxPos] = fMotionVector; }
#endif
#if defined FSR2_BIND_UAV_DILATED_DEPTH
IMAGE2D_RW(rw_dilatedDepth, r32f, FSR2_BIND_UAV_DILATED_DEPTH);
void StoreDilatedDepth(FFX_PARAMETER_IN FfxUInt32x2 iPxPos, FFX_PARAMETER_IN FfxFloat32 fDepth) { rw_dilatedDepth[iPxPos] = fDepth; }
#endif
#if defined FSR2_BIND_UAV_INTERNAL_UPSCALED
IMAGE2D_RW(rw_internal_upscaled_color, rgba16f, FSR2_BIND_UAV_INTERNAL_UPSCALED);
void StoreReprojectedHistory(FfxUInt32x2 iPxHistory, FfxFloat32x4 fHistory) { rw_internal_upscaled_color[iPxHistory] = fHistory; }
void StoreInternalColorAndWeight(FfxUInt32x2 iPxPos, FfxFloat32x4 fColorAndWeight) { rw_internal_upscaled_color[iPxPos] = fColorAndWeight; }
#endif
#if defined FSR2_BIND_UAV_UPSCALED_OUTPUT
IMAGE2D_RW(rw_upscaled_output, rgba16f, FSR2_BIND_UAV_UPSCALED_OUTPUT);   // FSR 2's own output texture; fsr2.cpp copies it to the caller's target
void StoreUpscaledOutput(FfxUInt32x2 iPxPos, FfxFloat32x3 fColor) { rw_upscaled_output[iPxPos] = FfxFloat32x4(fColor, 1.f); }
#endif
#if defined FSR2_BIND_UAV_LOCK_STATUS
IMAGE2D_RW(rw_lock_status, rg16f, FSR2_BIND_UAV_LOCK_STATUS);
void StoreLockStatus(FfxUInt32x2 iPxPos, FfxFloat32x2 fLockStatus) { rw_lock_status[iPxPos] = fLockStatus; }
#endif
#if defined FSR2_BIND_UAV_LOCK_INPUT_LUMA
IMAGE2D_RW(rw_lock_input_luma, r16f, FSR2_BIND_UAV_LOCK_INPUT_LUMA);
void StoreLockInputLuma(FfxUInt32x2 iPxPos, FfxFloat32 fLuma) { rw_lock_input_luma[iPxPos] = fLuma; }
#endif
#if defined FSR2_BIND_UAV_NEW_LOCKS
IMAGE2D_RW(rw_new_locks, r8, FSR2_BIND_UAV_NEW_LOCKS);
FfxFloat32 LoadRwNewLocks(FfxUInt32x2 iPxPos) { return rw_new_locks[iPxPos]; }
void StoreNewLocks(FfxUInt32x2 iPxPos, FfxFloat32 newLock) { rw_new_locks[iPxPos] = newLock; }
#endif
#if defined FSR2_BIND_UAV_PREPARED_INPUT_COLOR
IMAGE2D_RW(rw_prepared_input_color, rgba16f, FSR2_BIND_UAV_PREPARED_INPUT_COLOR);
void StorePreparedInputColor(FFX_PARAMETER_IN FfxUInt32x2 iPxPos, FFX_PARAMETER_IN FfxFloat32x4 fTonemapped) { rw_prepared_input_color[iPxPos] = fTonemapped; }
#endif
#if defined FSR2_BIND_UAV_LUMA_HISTORY
IMAGE2D_RW(rw_luma_history, rgba8, FSR2_BIND_UAV_LUMA_HISTORY);
void StoreLumaHistory(FfxUInt32x2 iPxPos, FfxFloat32x4 fLumaHistory) { rw_luma_history[iPxPos] = fLumaHistory; }
#endif
#if defined FSR2_BIND_UAV_DILATED_REACTIVE_MASKS
IMAGE2D_RW(rw_dilated_reactive_masks, rg8, FSR2_BIND_UAV_DILATED_REACTIVE_MASKS);
void StoreDilatedReactiveMasks(FFX_PARAMETER_IN FfxUInt32x2 iPxPos, FFX_PARAMETER_IN FfxFloat32x2 fDilatedReactiveMasks) { rw_dilated_reactive_masks[iPxPos] = fDilatedReactiveMasks; }
#endif
// The SPD outputs read across work groups by the last group: globally coherent (bgfx's macro has no such qualifier, the declaration is spelled out).
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE
FORMAT(r16f) globallycoherent RWTexture2D<float> rw_img_mip_shading_change : NUE_FSR2_REGISTER(u, FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE);
#endif
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
FORMAT(r16f) globallycoherent RWTexture2D<float> rw_img_mip_5 : NUE_FSR2_REGISTER(u, FSR2_BIND_UAV_EXPOSURE_MIP_5);
#endif
#if defined FSR2_BIND_UAV_AUTO_EXPOSURE
FORMAT(rg32f) RWTexture2D<float2> rw_auto_exposure : NUE_FSR2_REGISTER(u, FSR2_BIND_UAV_AUTO_EXPOSURE);   // bgfx's IMAGE2D has no rg32f
#endif
#if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
FORMAT(r32ui) globallycoherent RWTexture2D<uint> rw_spd_global_atomic : NUE_FSR2_REGISTER(u, FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC);
#endif

#endif // NUE_FFX_FSR2_CALLBACKS_BGFX_H
