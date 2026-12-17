// Arm ASR resource and constant access for bgfx compute shaders: NUE's replacement of Arm's ffxm_fsr2_callbacks_hlsl.h (Arm Accuracy Super Resolution 25.06,
// accuracy-super-resolution-generic-library 0501f490). The callback functions keep Arm's names, signatures and bodies so the pass headers in ffxm/ compile
// unchanged; what differs is how resources and constants are declared and read:
//   * every SRV is a bgfx sampler (SAMPLER2D / USAMPLER2D at stage FSR2_BIND_SRV_*), bound by arm_asr.cpp with linear clamp. Arm's resource reads
//     (texture[pos]) are texelFetch; Arm's s_LinearClamp SampleLevel is texture2DLod; Arm's s_PointClamp SampleLevel is a clamped texel read (point sampling
//     of the texel under the UV); Arm's Gather*Quad functions use the hardware gather (bgfxTextureGather0..2: GatherRed / Green / Blue, which ignores the
//     filter) except on the uint texture of the reconstructed depth, which bgfx declares without a sampler: there the four texels of the bilinear footprint
//     are read with clamped texelFetch in GatherRed's order (x = (u0, v1), y = (u1, v1), z = (u1, v0), w = (u0, v0)). One stage per resource: a pass binds at
//     most 16.
//   * every UAV is a bgfx image at stage FSR2_BIND_UAV_* with an explicit format (the format of Arm's resource table, ffxm_fsr2.cpp), bound with
//     bgfx::setImage. The render targets of Arm's fragment passes are images too; the pass files (shaders/cs_asr_*.sc) declare them and store the output
//     structs of Arm's pass functions into them.
//   * the constant buffers are bgfx uniforms (vec4 arrays): u_asr[8] = cbFSR2 in Arm's order, u_asr_pass[2] = cbSPD, cbRCAS or the accumulate flags.
//     Integers travel as floats (exact for sizes and counters below 2^24); RCAS's uint4 config is rebuilt from the sharpness as FsrRcasCon builds it.
// The source is HLSL for every target Arm ASR has here: bgfx's shaderc compiles DXBC / DXIL from HLSL, SPIR-V through glslang's HLSL front end and Metal from
// that SPIR-V. OpenGL / GLES are not targets of Arm ASR in NUE (Arm's own GLES 3.2 path is not ported).
//
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. (the parts of ffxm_fsr2_callbacks_hlsl.h kept here)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#ifndef NUE_FFXM_FSR2_CALLBACKS_BGFX_H
#define NUE_FFXM_FSR2_CALLBACKS_BGFX_H

#include "fsr2/ffxm_fsr2_resources.h"
#include "ffxm_core.h"

// ---- constants (cbFSR2): arm_asr.cpp fills them in this order
uniform vec4 u_asr[8];
uniform vec4 u_asr_pass[2];

FfxInt32x2 RenderSize() { return FfxInt32x2(u_asr[0].xy); }
FfxInt32x2 MaxRenderSize() { return FfxInt32x2(u_asr[0].zw); }
FfxInt32x2 DisplaySize() { return FfxInt32x2(u_asr[1].xy); }
FfxInt32x2 InputColorResourceDimensions() { return FfxInt32x2(u_asr[1].zw); }
FfxInt32x2 LumaMipDimensions() { return FfxInt32x2(u_asr[2].xy); }
FfxInt32 LumaMipLevelToUse() { return FfxInt32(u_asr[2].z); }
FfxInt32 FrameIndex() { return FfxInt32(u_asr[2].w); }
FfxFloat32x4 DeviceToViewSpaceTransformFactors() { return u_asr[3]; }
FfxFloat32x2 Jitter() { return u_asr[4].xy; }
FfxFloat32x2 MotionVectorScale() { return u_asr[4].zw; }
FfxFloat32x2 DownscaleFactor() { return u_asr[5].xy; }
FfxFloat32x2 MotionVectorJitterCancellation() { return u_asr[5].zw; }
FfxFloat32 PreExposure()
{
#if FFXM_FSR2_OPTION_SHADER_OPT_ULTRA_PERFORMANCE
    return 1.0;
#else
    return u_asr[6].x;
#endif
}
FfxFloat32 PreviousFramePreExposure() { return u_asr[6].y; }
FfxFloat32 TanHalfFoV() { return u_asr[6].z; }
FfxFloat32 JitterSequenceLength() { return u_asr[6].w; }
FfxFloat32 DeltaTime() { return u_asr[7].x; }
FfxFloat32 DynamicResChangeFactor() { return u_asr[7].y; }
FfxFloat32 ViewSpaceToMetersFactor() { return u_asr[7].z; }

#if defined(FSR2_BIND_CB_RCAS)
// cbRCAS: FsrRcasCon(con, 2 - 2 * sharpness) from the float exp2(-stops) that arm_asr.cpp passes: con.x its bits, con.y the pair of halves.
FfxUInt32x4 RCASConfig()
{
    const FfxFloat32 fSharp = u_asr_pass[0].x;
    return FfxUInt32x4(asuint(fSharp), f32tof16(fSharp) | (f32tof16(fSharp) << 16), 0u, 0u);
}
#endif

#if defined(FSR2_BIND_CB_SPD)
// cbSPD: u_asr_pass[0] = mips, numWorkGroups, workGroupOffset.xy; u_asr_pass[1].xy = renderSize
FfxUInt32 MipCount() { return FfxUInt32(u_asr_pass[0].x); }
FfxUInt32 NumWorkGroups() { return FfxUInt32(u_asr_pass[0].y); }
FfxUInt32x2 WorkGroupOffset() { return FfxUInt32x2(u_asr_pass[0].zw); }
FfxUInt32x2 SPD_RenderSize() { return FfxUInt32x2(u_asr_pass[1].xy); }
#endif

// The texel a point-clamp sample at fUV reads, and the four texels of a gather at fUV (GatherRed's order), clamped to the texture.
FfxInt32x2 NueAsrPointTexel(FfxFloat32x2 fUV, FfxFloat32x2 fSize)
{
    return FfxInt32x2(clamp(floor(fUV * fSize), FfxFloat32x2(0.0, 0.0), fSize - FfxFloat32x2(1.0, 1.0)));
}
void NueAsrGatherTexels(FfxFloat32x2 fUV, FfxFloat32x2 fSize, FFXM_PARAMETER_OUT FfxInt32x2 i00, FFXM_PARAMETER_OUT FfxInt32x2 i11)
{
    const FfxFloat32x2 fBase = floor(fUV * fSize - FfxFloat32x2(0.5, 0.5));
    i00 = FfxInt32x2(clamp(fBase, FfxFloat32x2(0.0, 0.0), fSize - FfxFloat32x2(1.0, 1.0)));
    i11 = FfxInt32x2(clamp(fBase + FfxFloat32x2(1.0, 1.0), FfxFloat32x2(0.0, 0.0), fSize - FfxFloat32x2(1.0, 1.0)));
}

// ---- SRVs (bgfx samplers)
#if defined FSR2_BIND_SRV_INPUT_COLOR
SAMPLER2D(r_input_color_jittered, FSR2_BIND_SRV_INPUT_COLOR);
#endif
#if defined FSR2_BIND_SRV_INPUT_MOTION_VECTORS
SAMPLER2D(r_input_motion_vectors, FSR2_BIND_SRV_INPUT_MOTION_VECTORS);
#endif
#if defined FSR2_BIND_SRV_INPUT_DEPTH
SAMPLER2D(r_input_depth, FSR2_BIND_SRV_INPUT_DEPTH);
#endif
#if defined FSR2_BIND_SRV_INPUT_EXPOSURE
SAMPLER2D(r_input_exposure, FSR2_BIND_SRV_INPUT_EXPOSURE);
#endif
#if defined FSR2_BIND_SRV_AUTO_EXPOSURE
SAMPLER2D(r_auto_exposure, FSR2_BIND_SRV_AUTO_EXPOSURE);
#endif
#if defined FSR2_BIND_SRV_REACTIVE_MASK
SAMPLER2D(r_reactive_mask, FSR2_BIND_SRV_REACTIVE_MASK);
#endif
#if defined FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK
SAMPLER2D(r_transparency_and_composition_mask, FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK);
#endif
#if defined FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH
USAMPLER2D(r_reconstructed_previous_nearest_depth, FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH);
#endif
#if defined FSR2_BIND_SRV_DILATED_MOTION_VECTORS
SAMPLER2D(r_dilated_motion_vectors, FSR2_BIND_SRV_DILATED_MOTION_VECTORS);
#endif
#if defined FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS
SAMPLER2D(r_previous_dilated_motion_vectors, FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS);
#endif
#if defined FSR2_BIND_SRV_DILATED_DEPTH
SAMPLER2D(r_dilatedDepth, FSR2_BIND_SRV_DILATED_DEPTH);
#endif
#if defined FSR2_BIND_SRV_INTERNAL_UPSCALED
SAMPLER2D(r_internal_upscaled_color, FSR2_BIND_SRV_INTERNAL_UPSCALED);
#endif
#if defined FSR2_BIND_SRV_LOCK_STATUS
SAMPLER2D(r_lock_status, FSR2_BIND_SRV_LOCK_STATUS);
#endif
#if defined FSR2_BIND_SRV_LOCK_INPUT_LUMA
SAMPLER2D(r_lock_input_luma, FSR2_BIND_SRV_LOCK_INPUT_LUMA);
#endif
#if defined FSR2_BIND_SRV_NEW_LOCKS
SAMPLER2D(r_new_locks, FSR2_BIND_SRV_NEW_LOCKS);
#endif
#if defined FSR2_BIND_SRV_PREPARED_INPUT_COLOR
SAMPLER2D(r_prepared_input_color, FSR2_BIND_SRV_PREPARED_INPUT_COLOR);
#endif
#if defined FSR2_BIND_SRV_LUMA_HISTORY
SAMPLER2D(r_luma_history, FSR2_BIND_SRV_LUMA_HISTORY);
#endif
#if defined FSR2_BIND_SRV_RCAS_INPUT
SAMPLER2D(r_rcas_input, FSR2_BIND_SRV_RCAS_INPUT);
#endif
#if defined FSR2_BIND_SRV_LANCZOS_LUT
SAMPLER2D(r_lanczos_lut, FSR2_BIND_SRV_LANCZOS_LUT);
#endif
#if defined FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS
SAMPLER2D(r_imgMips, FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS);
#endif
#if defined FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT
SAMPLER2D(r_upsample_maximum_bias_lut, FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT);
#endif
#if defined FSR2_BIND_SRV_DILATED_REACTIVE_MASKS
SAMPLER2D(r_dilated_reactive_masks, FSR2_BIND_SRV_DILATED_REACTIVE_MASKS);
#endif
#if defined FSR2_BIND_SRV_TEMPORAL_REACTIVE
SAMPLER2D(r_internal_temporal_reactive, FSR2_BIND_SRV_TEMPORAL_REACTIVE);
#endif

// ---- UAVs (bgfx images, Arm's formats). The SPD outputs read across work groups by the last group are globally coherent (bgfx's IMAGE2D macros have no
// such qualifier, and none for rg16f / r8 as float: those declarations are spelled out).
#if defined FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH
FORMAT(r32ui) RWTexture2D<uint> rw_reconstructed_previous_nearest_depth : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH);
#endif
#if defined FSR2_BIND_UAV_NEW_LOCKS
FORMAT(r8) RWTexture2D<unorm float> rw_new_locks : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_NEW_LOCKS);
#endif
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE
FORMAT(r16f) globallycoherent RWTexture2D<float> rw_img_mip_shading_change : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE);
#endif
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
FORMAT(r16f) globallycoherent RWTexture2D<float> rw_img_mip_5 : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_EXPOSURE_MIP_5);
#endif
#if defined FSR2_BIND_UAV_AUTO_EXPOSURE
FORMAT(rg16f) RWTexture2D<float2> rw_auto_exposure : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_AUTO_EXPOSURE);
#endif
#if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
FORMAT(r32ui) globallycoherent RWTexture2D<uint> rw_spd_global_atomic : NUE_ASR_REGISTER(u, FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC);
#endif

// ---- Arm's callback functions
#if defined(FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS)
FfxFloat32 LoadMipLuma(FfxUInt32x2 iPxPos, FfxUInt32 mipLevel)
{
    return texelFetch(r_imgMips, FfxInt32x2(iPxPos), FfxInt32(mipLevel)).x;
}
FfxFloat32 SampleMipLuma(FfxFloat32x2 fUV, FfxUInt32 mipLevel)
{
    return texture2DLod(r_imgMips, fUV, FfxFloat32(mipLevel)).x;
}
#endif

#if defined(FSR2_BIND_SRV_INPUT_DEPTH)
FfxFloat32 LoadInputDepth(FfxUInt32x2 iPxPos)
{
    return texelFetch(r_input_depth, FfxInt32x2(iPxPos), 0).x;
}
/*
   dd00 (-1,1)  *------* dd10 (0,-1)
                |      |
                |      |
   dd01 (-1,0)  *------* dd11 (0,0)
*/
void GatherInputDepthRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FfxFloat32 dd00,
    FFXM_PARAMETER_INOUT FfxFloat32 dd10,
    FFXM_PARAMETER_INOUT FfxFloat32 dd01,
    FFXM_PARAMETER_INOUT FfxFloat32 dd11)
{
    FfxFloat32x4 rrrr = bgfxTextureGather0(r_input_depth, fUV);
    dd01 = FfxFloat32(rrrr.x);
    dd11 = FfxFloat32(rrrr.y);
    dd10 = FfxFloat32(rrrr.z);
    dd00 = FfxFloat32(rrrr.w);
}
FfxFloat32 SampleInputDepth(FfxFloat32x2 fUV)
{
    return texture2DLod(r_input_depth, fUV, 0.0).x;
}
#endif

FfxFloat32 LoadReactiveMask(FfxUInt32x2 iPxPos)
{
#if defined(FSR2_BIND_SRV_REACTIVE_MASK)
    return texelFetch(r_reactive_mask, FfxInt32x2(iPxPos), 0).x;
#else
    return 0.0;
#endif
}
void GatherReactiveRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col11)
{
#if defined(FSR2_BIND_SRV_REACTIVE_MASK)
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_reactive_mask, fUV));
    col01 = FFXM_MIN16_F(rrrr.x);
    col11 = FFXM_MIN16_F(rrrr.y);
    col10 = FFXM_MIN16_F(rrrr.z);
    col00 = FFXM_MIN16_F(rrrr.w);
#endif
}

FfxFloat32 LoadTransparencyAndCompositionMask(FfxUInt32x2 iPxPos)
{
#if defined(FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK)
    return texelFetch(r_transparency_and_composition_mask, FfxInt32x2(iPxPos), 0).x;
#else
    return 0.0;
#endif
}
void GatherTransparencyAndCompositionMaskRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col11)
{
#if defined(FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK)
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_transparency_and_composition_mask, fUV));
    col01 = FFXM_MIN16_F(rrrr.x);
    col11 = FFXM_MIN16_F(rrrr.y);
    col10 = FFXM_MIN16_F(rrrr.z);
    col00 = FFXM_MIN16_F(rrrr.w);
#endif
}

#if defined(FSR2_BIND_SRV_INPUT_COLOR)
FFXM_MIN16_F3 LoadInputColor(FfxUInt32x2 iPxPos)
{
    return FFXM_MIN16_F3(texelFetch(r_input_color_jittered, FfxInt32x2(iPxPos), 0).rgb);
}
void GatherInputColorRGBQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col11)
{
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_input_color_jittered, fUV));
    FFXM_MIN16_F4 gggg = FFXM_MIN16_F4(bgfxTextureGather1(r_input_color_jittered, fUV));
    FFXM_MIN16_F4 bbbb = FFXM_MIN16_F4(bgfxTextureGather2(r_input_color_jittered, fUV));
    col01 = FFXM_MIN16_F3(rrrr.x, gggg.x, bbbb.x);
    col11 = FFXM_MIN16_F3(rrrr.y, gggg.y, bbbb.y);
    col10 = FFXM_MIN16_F3(rrrr.z, gggg.z, bbbb.z);
    col00 = FFXM_MIN16_F3(rrrr.w, gggg.w, bbbb.w);
}
FFXM_MIN16_F3 SampleInputColor(FfxFloat32x2 fUV)
{
    return FFXM_MIN16_F3(texture2DLod(r_input_color_jittered, fUV, 0.0).rgb);
}
#endif

#if defined(FSR2_BIND_SRV_PREPARED_INPUT_COLOR)
FFXM_MIN16_F3 LoadPreparedInputColor(FfxUInt32x2 iPxPos)
{
    return FFXM_MIN16_F3(texelFetch(r_prepared_input_color, FfxInt32x2(iPxPos), 0).xyz);
}
FFXM_MIN16_F3 SamplePreparedInputColor(FfxFloat32x2 fUV)   // Arm: s_PointClamp
{
    return FFXM_MIN16_F3(texelFetch(r_prepared_input_color, NueAsrPointTexel(fUV, textureSize(r_prepared_input_color, 0)), 0).xyz);
}
void GatherPreparedInputColorRGBQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F3 col11)
{
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_prepared_input_color, fUV));
    FFXM_MIN16_F4 gggg = FFXM_MIN16_F4(bgfxTextureGather1(r_prepared_input_color, fUV));
    FFXM_MIN16_F4 bbbb = FFXM_MIN16_F4(bgfxTextureGather2(r_prepared_input_color, fUV));
    col01 = FFXM_MIN16_F3(rrrr.x, gggg.x, bbbb.x);
    col11 = FFXM_MIN16_F3(rrrr.y, gggg.y, bbbb.y);
    col10 = FFXM_MIN16_F3(rrrr.z, gggg.z, bbbb.z);
    col00 = FFXM_MIN16_F3(rrrr.w, gggg.w, bbbb.w);
}
#endif

#if defined(FSR2_BIND_SRV_INPUT_MOTION_VECTORS)
FFXM_MIN16_F2 LoadInputMotionVector(FfxUInt32x2 iPxDilatedMotionVectorPos)
{
    FFXM_MIN16_F2 fSrcMotionVector = FFXM_MIN16_F2(texelFetch(r_input_motion_vectors, FfxInt32x2(iPxDilatedMotionVectorPos), 0).xy);

    FFXM_MIN16_F2 fUvMotionVector = fSrcMotionVector * MotionVectorScale();

#if FFXM_FSR2_OPTION_JITTERED_MOTION_VECTORS
    fUvMotionVector -= MotionVectorJitterCancellation();
#endif

    return fUvMotionVector;
}
void GatherInputMotionVectorRGQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F2 col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F2 col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F2 col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F2 col11)
{
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_input_motion_vectors, fUV));
    FFXM_MIN16_F4 gggg = FFXM_MIN16_F4(bgfxTextureGather1(r_input_motion_vectors, fUV));
    col01 = FFXM_MIN16_F2(rrrr.x, gggg.x) * MotionVectorScale();
    col11 = FFXM_MIN16_F2(rrrr.y, gggg.y) * MotionVectorScale();
    col10 = FFXM_MIN16_F2(rrrr.z, gggg.z) * MotionVectorScale();
    col00 = FFXM_MIN16_F2(rrrr.w, gggg.w) * MotionVectorScale();
#if FFXM_FSR2_OPTION_JITTERED_MOTION_VECTORS
    col01 -= MotionVectorJitterCancellation();
    col11 -= MotionVectorJitterCancellation();
    col10 -= MotionVectorJitterCancellation();
    col00 -= MotionVectorJitterCancellation();
#endif
}
#endif

#if defined(FSR2_BIND_SRV_INTERNAL_UPSCALED)
FFXM_MIN16_F4 LoadHistory(FfxUInt32x2 iPxHistory)
{
    return FFXM_MIN16_F4(texelFetch(r_internal_upscaled_color, FfxInt32x2(iPxHistory), 0));
}
FFXM_MIN16_F4 SampleUpscaledHistory(FfxFloat32x2 fUV)
{
    return FFXM_MIN16_F4(texture2DLod(r_internal_upscaled_color, fUV, 0.0));
}
void GatherHistoryColorRGBQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F4 col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F4 col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F4 col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F4 col11)
{
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_internal_upscaled_color, fUV));
    FFXM_MIN16_F4 gggg = FFXM_MIN16_F4(bgfxTextureGather1(r_internal_upscaled_color, fUV));
    FFXM_MIN16_F4 bbbb = FFXM_MIN16_F4(bgfxTextureGather2(r_internal_upscaled_color, fUV));
    col01 = FFXM_MIN16_F4(rrrr.x, gggg.x, bbbb.x, 0.0f);
    col11 = FFXM_MIN16_F4(rrrr.y, gggg.y, bbbb.y, 0.0f);
    col10 = FFXM_MIN16_F4(rrrr.z, gggg.z, bbbb.z, 0.0f);
    col00 = FFXM_MIN16_F4(rrrr.w, gggg.w, bbbb.w, 0.0f);
}
#endif

#if defined(FSR2_BIND_SRV_LUMA_HISTORY)
FFXM_MIN16_F4 SampleLumaHistory(FfxFloat32x2 fUV)
{
    return FFXM_MIN16_F4(texture2DLod(r_luma_history, fUV, 0.0));
}
#endif

FFXM_MIN16_F4 LoadRCAS_Input(FfxInt32x2 iPxPos)
{
#if defined(FSR2_BIND_SRV_RCAS_INPUT)
    return FFXM_MIN16_F4(texelFetch(r_rcas_input, iPxPos, 0));
#else
    return FFXM_MIN16_F4(0.0, 0.0, 0.0, 0.0);
#endif
}

#if defined(FSR2_BIND_SRV_LOCK_STATUS)
FfxFloat32x2 LoadLockStatus(FfxUInt32x2 iPxPos)
{
    return texelFetch(r_lock_status, FfxInt32x2(iPxPos), 0).xy;
}
#endif

FFXM_MIN16_F LoadLockInputLuma(FfxUInt32x2 iPxPos)
{
#if defined(FSR2_BIND_SRV_LOCK_INPUT_LUMA)
    return FFXM_MIN16_F(texelFetch(r_lock_input_luma, FfxInt32x2(iPxPos), 0).x);
#else
    return 0.0;
#endif
}
void GatherLockInputLumaRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col00,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col10,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col01,
    FFXM_PARAMETER_INOUT FFXM_MIN16_F col11)
{
    FFXM_MIN16_F4 rrrr = FFXM_MIN16_F4(0.0, 0.0, 0.0, 0.0);
#if defined(FSR2_BIND_SRV_LOCK_INPUT_LUMA)
    rrrr = FFXM_MIN16_F4(bgfxTextureGather0(r_lock_input_luma, fUV));
#endif
    col01 = FFXM_MIN16_F(rrrr.x);
    col11 = FFXM_MIN16_F(rrrr.y);
    col10 = FFXM_MIN16_F(rrrr.z);
    col00 = FFXM_MIN16_F(rrrr.w);
}

#if defined(FSR2_BIND_SRV_NEW_LOCKS)
FfxFloat32 LoadNewLocks(FfxUInt32x2 iPxPos)
{
    return texelFetch(r_new_locks, FfxInt32x2(iPxPos), 0).x;
}
#endif

#if defined(FSR2_BIND_UAV_NEW_LOCKS)
FFXM_MIN16_F LoadRwNewLocks(FfxUInt32x2 iPxPos)
{
    return FFXM_MIN16_F(rw_new_locks[iPxPos]);
}
void StoreNewLocks(FfxUInt32x2 iPxPos, FfxFloat32 newLock)
{
    rw_new_locks[iPxPos] = newLock;
}
#endif

#if defined(FSR2_BIND_SRV_PREPARED_INPUT_COLOR)
FfxFloat32 SampleDepthClip(FfxFloat32x2 fUV)
{
    return texture2DLod(r_prepared_input_color, fUV, 0.0).w;
}
#endif

#if defined(FSR2_BIND_SRV_LOCK_STATUS)
FFXM_MIN16_F2 SampleLockStatus(FfxFloat32x2 fUV)
{
    FFXM_MIN16_F2 fLockStatus = FFXM_MIN16_F2(texture2DLod(r_lock_status, fUV, 0.0).xy);
    return fLockStatus;
}
#endif

#if defined(FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH)
FfxFloat32 LoadReconstructedPrevDepth(FfxUInt32x2 iPxPos)
{
    return asfloat(texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(iPxPos), 0).x);
}
/*
   d00 (-1,1) *------* d10 (0,-1)
              |      |
              |      |
   d01 (-1,0) *------* d11 (0,0)
*/
void GatherReconstructedPreviousDepthRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FfxFloat32 d00,
    FFXM_PARAMETER_INOUT FfxFloat32 d10,
    FFXM_PARAMETER_INOUT FfxFloat32 d01,
    FFXM_PARAMETER_INOUT FfxFloat32 d11)
{
    // bgfx declares a uint texture without a sampler: the gather footprint is read texel by texel (GatherRed's order)
    FfxInt32x2 i00, i11;
    NueAsrGatherTexels(fUV, textureSize(r_reconstructed_previous_nearest_depth, 0), i00, i11);
    FfxUInt32x4 rrrr = FfxUInt32x4(texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(i00.x, i11.y), 0).x,
                                   texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(i11.x, i11.y), 0).x,
                                   texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(i11.x, i00.y), 0).x,
                                   texelFetch(r_reconstructed_previous_nearest_depth, FfxInt32x2(i00.x, i00.y), 0).x);
    d01 = FfxFloat32(asfloat(rrrr.x));
    d11 = FfxFloat32(asfloat(rrrr.y));
    d10 = FfxFloat32(asfloat(rrrr.z));
    d00 = FfxFloat32(asfloat(rrrr.w));
}
#endif

#if defined(FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH)
void StoreReconstructedDepth(FfxUInt32x2 iPxSample, FfxFloat32 fDepth)
{
    FfxUInt32 uDepth = asuint(fDepth);

    #if FFXM_FSR2_OPTION_INVERTED_DEPTH
        InterlockedMax(rw_reconstructed_previous_nearest_depth[iPxSample], uDepth);
    #else
        InterlockedMin(rw_reconstructed_previous_nearest_depth[iPxSample], uDepth); // min for standard, max for inverted depth
    #endif
}
void SetReconstructedDepth(FfxUInt32x2 iPxSample, const FfxUInt32 uValue)
{
    rw_reconstructed_previous_nearest_depth[iPxSample] = uValue;
}
#endif

FFXM_MIN16_F2 LoadDilatedMotionVector(FfxUInt32x2 iPxInput)
{
#if defined(FSR2_BIND_SRV_DILATED_MOTION_VECTORS)
    return FFXM_MIN16_F2(texelFetch(r_dilated_motion_vectors, FfxInt32x2(iPxInput), 0).xy);
#else
    return FFXM_MIN16_F2(0.0, 0.0);
#endif
}

#if defined(FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS)
FFXM_MIN16_F2 LoadPreviousDilatedMotionVector(FfxUInt32x2 iPxInput)
{
    return FFXM_MIN16_F2(texelFetch(r_previous_dilated_motion_vectors, FfxInt32x2(iPxInput), 0).xy);
}
#endif

FFXM_MIN16_F2 SamplePreviousDilatedMotionVector(FfxFloat32x2 uv)
{
#if defined(FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS)
    return FFXM_MIN16_F2(texture2DLod(r_previous_dilated_motion_vectors, uv, 0.0).xy);
#else
    return FFXM_MIN16_F2(0.0, 0.0);
#endif
}

FfxFloat32 LoadDilatedDepth(FfxUInt32x2 iPxInput)
{
#if defined(FSR2_BIND_SRV_DILATED_DEPTH)
    return texelFetch(r_dilatedDepth, FfxInt32x2(iPxInput), 0).x;
#else
    return 0.0;
#endif
}
void GatherDilatedDepthRQuad(FfxFloat32x2 fUV,
    FFXM_PARAMETER_INOUT FfxFloat32 dd00,
    FFXM_PARAMETER_INOUT FfxFloat32 dd10,
    FFXM_PARAMETER_INOUT FfxFloat32 dd01,
    FFXM_PARAMETER_INOUT FfxFloat32 dd11)
{
    FfxFloat32x4 rrrr = FfxFloat32x4(0.0, 0.0, 0.0, 0.0);
#if defined(FSR2_BIND_SRV_DILATED_DEPTH)
    rrrr = bgfxTextureGather0(r_dilatedDepth, fUV);
#endif
    dd01 = FfxFloat32(rrrr.x);
    dd11 = FfxFloat32(rrrr.y);
    dd10 = FfxFloat32(rrrr.z);
    dd00 = FfxFloat32(rrrr.w);
}

#if defined(FSR2_BIND_SRV_INPUT_EXPOSURE)
FfxFloat32 Exposure()
{
    FfxFloat32 exposure = texelFetch(r_input_exposure, FfxInt32x2(0, 0), 0).x;

    if (exposure == 0.0f) {
        exposure = 1.0f;
    }

    return exposure;
}
#endif

#if defined(FSR2_BIND_SRV_AUTO_EXPOSURE)
FfxFloat32 AutoExposure()
{
    FfxFloat32 exposure = texelFetch(r_auto_exposure, FfxInt32x2(0, 0), 0).x;

    if (exposure == 0.0f) {
        exposure = 1.0f;
    }

    return exposure;
}
#endif

FfxFloat32 SampleLanczos2Weight(FfxFloat32 x)
{
#if defined(FSR2_BIND_SRV_LANCZOS_LUT)
    return texture2DLod(r_lanczos_lut, FfxFloat32x2(x / 2, 0.5f), 0.0).x;
#else
    return 0.f;
#endif
}

#if defined(FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT)
FfxFloat32 SampleUpsampleMaximumBias(FfxFloat32x2 uv)
{
    // Stored as a SNORM, so make sure to multiply by 2 to retrieve the actual expected range.
    return FfxFloat32(2.0) * texture2DLod(r_upsample_maximum_bias_lut, abs(uv) * 2.0, 0.0).x;
}
#endif

#if defined(FSR2_BIND_SRV_TEMPORAL_REACTIVE)
FfxFloat32 SampleTemporalReactive(FfxFloat32x2 fUV)
{
    return texture2DLod(r_internal_temporal_reactive, fUV, 0.0).x;
}
#endif

#if defined(FSR2_BIND_SRV_DILATED_REACTIVE_MASKS)
FFXM_MIN16_F2 SampleDilatedReactiveMasks(FfxFloat32x2 fUV)
{
    return FFXM_MIN16_F2(texture2DLod(r_dilated_reactive_masks, fUV, 0.0).xy);
}
FFXM_MIN16_F2 LoadDilatedReactiveMasks(FFXM_PARAMETER_IN FfxUInt32x2 iPxPos)
{
    return FFXM_MIN16_F2(texelFetch(r_dilated_reactive_masks, FfxInt32x2(iPxPos), 0).xy);
}
#endif

FfxFloat32x2 SPD_LoadExposureBuffer()
{
#if defined FSR2_BIND_UAV_AUTO_EXPOSURE
    return rw_auto_exposure[FfxInt32x2(0, 0)].rg;
#else
    return FfxFloat32x2(0.f, 0.f);
#endif // #if defined FSR2_BIND_UAV_AUTO_EXPOSURE
}

void SPD_SetExposureBuffer(FfxFloat32x2 value)
{
#if defined FSR2_BIND_UAV_AUTO_EXPOSURE
    rw_auto_exposure[FfxInt32x2(0, 0)] = value;
#endif // #if defined FSR2_BIND_UAV_AUTO_EXPOSURE
}

FfxFloat32x4 SPD_LoadMipmap5(FfxInt32x2 iPxPos)
{
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
    return FfxFloat32x4(rw_img_mip_5[iPxPos], 0, 0, 0);
#else
    return FfxFloat32x4(0.f, 0.f, 0.f, 0.f);
#endif // #if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
}

void SPD_SetMipmap(FfxInt32x2 iPxPos, FfxUInt32 slice, FfxFloat32 value)
{
    switch (slice)
    {
    case FFXM_FSR2_SHADING_CHANGE_MIP_LEVEL:
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE
        rw_img_mip_shading_change[iPxPos] = value;
#endif // #if defined FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE
        break;
    case 5:
#if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
        rw_img_mip_5[iPxPos] = value;
#endif // #if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
        break;
    default:

        // avoid flattened side effect
#if defined(FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE)
        rw_img_mip_shading_change[iPxPos] = rw_img_mip_shading_change[iPxPos];
#elif defined(FSR2_BIND_UAV_EXPOSURE_MIP_5)
        rw_img_mip_5[iPxPos] = rw_img_mip_5[iPxPos];
#endif // #if defined FSR2_BIND_UAV_EXPOSURE_MIP_5
        break;
    }
}

void SPD_IncreaseAtomicCounter(inout FfxUInt32 spdCounter)
{
#if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
    InterlockedAdd(rw_spd_global_atomic[FfxInt32x2(0, 0)], 1, spdCounter);
#endif // #if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
}

void SPD_ResetAtomicCounter()
{
#if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
    rw_spd_global_atomic[FfxInt32x2(0, 0)] = 0;
#endif // #if defined FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC
}

#endif // NUE_FFXM_FSR2_CALLBACKS_BGFX_H
