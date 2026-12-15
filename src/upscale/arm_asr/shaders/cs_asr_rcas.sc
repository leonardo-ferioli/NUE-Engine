// Arm ASR pass: RCAS sharpening of the accumulated colour into the output (Arm's fragment pass ffxm_fsr2_rcas_pass_fs.hlsl as a bgfx compute shader: one
// thread per output pixel; the render target is NUE's RGBA16F output image).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define FSR2_BIND_SRV_INPUT_EXPOSURE 0
#define FSR2_BIND_SRV_RCAS_INPUT     1
#define FSR2_BIND_CB_RCAS            1

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_rcas.h"

IMAGE2D_RW(rw_upscaled_output, rgba16f, 2);

NUM_THREADS(8, 8, 1)
void main()
{
	NUE_ASR_FRAGMENT_PIXEL(uPixelCoord, DisplaySize());
	RCASOutputs result = RCAS(FfxUInt32x2(uPixelCoord));
	rw_upscaled_output[uPixelCoord] = FfxFloat32x4(result.fUpscaledColor, 1.0);
}
