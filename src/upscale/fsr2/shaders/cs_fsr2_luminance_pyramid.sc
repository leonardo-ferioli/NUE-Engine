// FSR 2 pass: luminance pyramid with AMD's single pass downsampler (SPD): auto exposure and the shading-change mip (AMD
// ffx_fsr2_compute_luminance_pyramid_pass.hlsl as a bgfx compute shader, without wave operations).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#include "fsr2_pass.sh"

#define FSR2_BIND_SRV_INPUT_COLOR              0
#define FSR2_BIND_UAV_SPD_GLOBAL_ATOMIC        1
#define FSR2_BIND_UAV_EXPOSURE_MIP_LUMA_CHANGE 2
#define FSR2_BIND_UAV_EXPOSURE_MIP_5           3
#define FSR2_BIND_UAV_AUTO_EXPOSURE            4

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"

// cbSPD (fsr2.cpp): u_fsr2_pass[0] = mips, numWorkGroups, workGroupOffset.xy; u_fsr2_pass[1].xy = renderSize
FfxUInt32 MipCount() { return FfxUInt32(u_fsr2_pass[0].x); }
FfxUInt32 NumWorkGroups() { return FfxUInt32(u_fsr2_pass[0].y); }
FfxUInt32x2 WorkGroupOffset() { return FfxUInt32x2(u_fsr2_pass[0].zw); }
FfxUInt32x2 SPD_RenderSize() { return FfxUInt32x2(u_fsr2_pass[1].xy); }

FfxFloat32x2 SPD_LoadExposureBuffer() { return rw_auto_exposure[FfxInt32x2(0, 0)]; }
void SPD_SetExposureBuffer(FfxFloat32x2 value) { rw_auto_exposure[FfxInt32x2(0, 0)] = value; }
FfxFloat32x4 SPD_LoadMipmap5(FfxInt32x2 iPxPos) { return FfxFloat32x4(rw_img_mip_5[iPxPos], 0, 0, 0); }
void SPD_SetMipmap(FfxInt32x2 iPxPos, FfxInt32 slice, FfxFloat32 value)
{
	switch (slice)
	{
	case FFX_FSR2_SHADING_CHANGE_MIP_LEVEL:
		rw_img_mip_shading_change[iPxPos] = value;
		break;
	case 5:
		rw_img_mip_5[iPxPos] = value;
		break;
	default:
		// avoid flattened side effect
		rw_img_mip_shading_change[iPxPos] = rw_img_mip_shading_change[iPxPos];
		break;
	}
}
void SPD_IncreaseAtomicCounter(inout FfxUInt32 spdCounter) { InterlockedAdd(rw_spd_global_atomic[FfxInt32x2(0, 0)], 1, spdCounter); }
void SPD_ResetAtomicCounter() { rw_spd_global_atomic[FfxInt32x2(0, 0)] = 0; }

#include "ffx_fsr2_compute_luminance_pyramid.h"

NUM_THREADS(256, 1, 1)
void main()
{
	ComputeAutoExposure(gl_WorkGroupID, gl_LocalInvocationIndex);
}
