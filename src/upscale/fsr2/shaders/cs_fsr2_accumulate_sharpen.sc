// FSR 2 pass: accumulate (reproject the history, upsample, lock status, luma history) with sharpening after it (RCAS reads this pass's colour) (AMD
// ffx_fsr2_accumulate_pass.hlsl as a bgfx compute shader; FFX_FSR2_OPTION_APPLY_SHARPENING = 1). 15 bgfx stages (no Lanczos LUT: approximation, type 2).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#define FFX_FSR2_OPTION_APPLY_SHARPENING 1
#include "fsr2_pass.sh"

#define FSR2_BIND_SRV_INPUT_EXPOSURE           0
#define FSR2_BIND_SRV_DILATED_REACTIVE_MASKS   1
#define FSR2_BIND_SRV_DILATED_MOTION_VECTORS   2
#define FSR2_BIND_SRV_INTERNAL_UPSCALED        3
#define FSR2_BIND_SRV_LOCK_STATUS              4
#define FSR2_BIND_SRV_PREPARED_INPUT_COLOR     5
#define FSR2_BIND_SRV_UPSCALE_MAXIMUM_BIAS_LUT 6
#define FSR2_BIND_SRV_SCENE_LUMINANCE_MIPS     7
#define FSR2_BIND_SRV_AUTO_EXPOSURE            8
#define FSR2_BIND_SRV_LUMA_HISTORY             9
#define FSR2_BIND_UAV_INTERNAL_UPSCALED        10
#define FSR2_BIND_UAV_LOCK_STATUS              11
#define FSR2_BIND_UAV_UPSCALED_OUTPUT          12
#define FSR2_BIND_UAV_NEW_LOCKS                13
#define FSR2_BIND_UAV_LUMA_HISTORY             14

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"
#include "ffx_fsr2_sample.h"
#include "ffx_fsr2_upsample.h"
#include "ffx_fsr2_postprocess_lock_status.h"
#include "ffx_fsr2_reproject.h"
#include "ffx_fsr2_accumulate.h"

NUM_THREADS(8, 8, 1)
void main()
{
	uint2 uGroupId = gl_WorkGroupID.xy;
	const uint GroupRows = (uint(DisplaySize().y) + 8u - 1u) / 8u;
	uGroupId.y = GroupRows - uGroupId.y - 1u;
	uint2 uDispatchThreadId = uGroupId * uint2(8, 8) + gl_LocalInvocationID.xy;
	Accumulate(uDispatchThreadId);
}
