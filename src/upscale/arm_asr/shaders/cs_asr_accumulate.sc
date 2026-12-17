// Arm ASR pass: accumulate (reproject the history, upsample, lock status, luma history or temporal reactive) at the output size (Arm's fragment pass
// ffxm_fsr2_accumulate_pass_fs.hlsl as a bgfx compute shader: one thread per output pixel; the render targets of Arm's pass are images). Quality preset; the
// _bal / _perf files set Arm's Balanced / Performance preset first (Performance only with HDR colour input: arm_asr.cpp always runs it so, because Arm's
// LDR path mixes the tonemapped upsampled colour with the linear history). Arm's sharpening permutation only drops the store of fColor (RCAS writes the
// output instead): here one shader does both, u_asr_pass[0].x = 1 skips that store.
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define NUE_ASR_SEPARATE_TEMPORAL_REACTIVE (FFXM_FSR2_OPTION_SHADER_OPT_BALANCED || FFXM_FSR2_OPTION_SHADER_OPT_PERFORMANCE)

#define FSR2_BIND_SRV_INPUT_EXPOSURE           0
#define FSR2_BIND_SRV_DILATED_REACTIVE_MASKS   1
#define FSR2_BIND_SRV_DILATED_MOTION_VECTORS   2
#define FSR2_BIND_SRV_INTERNAL_UPSCALED        3
#define FSR2_BIND_SRV_LOCK_STATUS              4
#define FSR2_BIND_SRV_PREPARED_INPUT_COLOR     5
#define FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT 6
#define FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS     7
#define FSR2_BIND_SRV_AUTO_EXPOSURE            8
#if NUE_ASR_SEPARATE_TEMPORAL_REACTIVE
#define FSR2_BIND_SRV_TEMPORAL_REACTIVE        9
#define FSR2_BIND_SRV_LUMA_HISTORY             15   // Arm binds it for every preset; Balanced / Performance never call the function that reads it
#else
#define FSR2_BIND_SRV_LUMA_HISTORY             9
#endif
#define FSR2_BIND_UAV_NEW_LOCKS                10
// no Lanczos LUT: with FFXM_HALF Arm's reprojection and upsampling use the Lanczos approximation

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_sample.h"
#include "fsr2/ffxm_fsr2_upsample.h"
#include "fsr2/ffxm_fsr2_postprocess_lock_status.h"
#include "fsr2/ffxm_fsr2_reproject.h"

// DXBC only: fxc rejects Arm's Accumulate with X3508 ("initReactiveMaskFactors: output parameter 'params' not completely initialized"): InitParams fills 7
// of the 11 fields of AccumulationPassCommonParams and Accumulate passes the struct as inout before the other four are assigned (dxc and glslang accept it).
// Without editing Arm's header, the call is routed through NueAsrInitParams, which returns Arm's InitParams result with the four fields set to 0 (nothing
// reads them before Arm assigns them: no value changes). The definition `InitParams(FfxInt32x2 iPxHrPos)` becomes ArmInitParams, the call
// `InitParams(iPxHrPos)` becomes NueAsrInitParams.
#define NUE_ASR_FXC (BGFX_SHADER_LANGUAGE_HLSL > 0 && BGFX_SHADER_LANGUAGE_HLSL < 600)
#if NUE_ASR_FXC
#define InitParams(_arg) NUE_ASR_INIT_PARAMS_ ## _arg)
#define NUE_ASR_INIT_PARAMS_FfxInt32x2 ArmInitParams(FfxInt32x2
#define NUE_ASR_INIT_PARAMS_iPxHrPos NueAsrInitParams(iPxHrPos
AccumulationPassCommonParams NueAsrInitParams(FfxInt32x2 iPxHrPos);
#endif

#include "fsr2/ffxm_fsr2_accumulate.h"

#if NUE_ASR_FXC
AccumulationPassCommonParams NueAsrInitParams(FfxInt32x2 iPxHrPos)
{
	const AccumulationPassCommonParams arm = ArmInitParams(iPxHrPos);
	AccumulationPassCommonParams params = (AccumulationPassCommonParams)0;
	params.iPxHrPos = arm.iPxHrPos;
	params.fHrUv = arm.fHrUv;
	params.fLrUv_HwSampler = arm.fLrUv_HwSampler;
	params.fMotionVector = arm.fMotionVector;
	params.fReprojectedHrUv = arm.fReprojectedHrUv;
	params.fHrVelocity = arm.fHrVelocity;
	params.bIsExistingSample = arm.bIsExistingSample;
	return params;
}
#endif

// Arm's render targets: the internal upscaled colour (RGBA16F colour and temporal reactive; Balanced / Performance: R11G11B10F colour and a separate R8_SNORM
// temporal reactive), the lock status (RG16F), the luma history (RGBA8, Quality only), and the output colour (NUE's RGBA16F, copied to the caller's target)
#if NUE_ASR_SEPARATE_TEMPORAL_REACTIVE
FORMAT(r11fg11fb10f) RWTexture2D<float4> rw_internal_upscaled_color : REGISTER(u, 11);
FORMAT(r8snorm) RWTexture2D<snorm float> rw_internal_temporal_reactive : REGISTER(u, 12);
#else
IMAGE2D_RW(rw_internal_upscaled_color, rgba16f, 11);
IMAGE2D_RW(rw_luma_history, rgba8, 12);
#endif
IMAGE2D_RW(rw_lock_status, rg16f, 13);
IMAGE2D_RW(rw_upscaled_output, rgba16f, 14);

// The R11G11B10F history (Balanced / Performance) is a render target in Arm's fragment pass and a typed UAV store here. On the machine this was verified on
// (AMD, Direct3D 11 / 12) that store does not round to nearest: storing the nearest R11G11B10F value first changed the results (Performance preset, the
// HDR scene of tests/upscale/gpu/test_temporal.cpp, 48 frames: 0.076 -> 0.060 mean error), which it could not if the store rounded to nearest. The value
// stored is the nearest R11G11B10F value (6-bit mantissas for R and G, 5-bit for B), whatever the store's own rounding.
FfxFloat32x3 NueAsrNearestR11G11B10F(FfxFloat32x3 c)
{
	c = max(c, FfxFloat32x3(0.0, 0.0, 0.0));
	const FfxFloat32x3 e = floor(log2(max(c, FfxFloat32x3(6.103515625e-05, 6.103515625e-05, 6.103515625e-05))));   // 2^-14: the smallest normal
	const FfxFloat32x3 ulp = exp2(e - FfxFloat32x3(6.0, 6.0, 5.0));
	return round(c / ulp) * ulp;
}

NUM_THREADS(8, 8, 1)
void main()
{
	NUE_ASR_FRAGMENT_PIXEL(uPixelCoord, DisplaySize());
	AccumulateOutputs result = Accumulate(uPixelCoord);
#if NUE_ASR_SEPARATE_TEMPORAL_REACTIVE
	rw_internal_upscaled_color[uPixelCoord] = FfxFloat32x4(NueAsrNearestR11G11B10F(result.fUpscaledColor), 1.0);
	rw_internal_temporal_reactive[uPixelCoord] = result.fTemporalReactive;
#else
	rw_internal_upscaled_color[uPixelCoord] = result.fColorAndWeight;
	rw_luma_history[uPixelCoord] = result.fLumaHistory;
#endif
	rw_lock_status[uPixelCoord] = result.fLockStatus;
	if (u_asr_pass[0].x == 0.0)
		rw_upscaled_output[uPixelCoord] = FfxFloat32x4(result.fColor, 1.0);
}
