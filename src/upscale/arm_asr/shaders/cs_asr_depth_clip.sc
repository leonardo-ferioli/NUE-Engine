// Arm ASR pass: depth clip, prepared input colour, dilated reactive masks (Arm's fragment pass ffxm_fsr2_depth_clip_pass_fs.hlsl as a bgfx compute shader:
// one thread per render pixel; the render targets of Arm's pass are images). The prepared colour is RGBA16F, or RGBA8 tonemapped RGB with the Performance
// preset (Arm's FFXM_SHADER_QUALITY_OPT_TONEMAPPED_RGB_PREPARED_INPUT_COLOR).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define FSR2_BIND_SRV_RECONSTRUCTED_PREV_NEAREST_DEPTH  0
#define FSR2_BIND_SRV_DILATED_MOTION_VECTORS            1
#define FSR2_BIND_SRV_DILATED_DEPTH                     2
#define FSR2_BIND_SRV_REACTIVE_MASK                     3
#define FSR2_BIND_SRV_TRANSPARENCY_AND_COMPOSITION_MASK 4
#define FSR2_BIND_SRV_PREVIOUS_DILATED_MOTION_VECTORS   5
#define FSR2_BIND_SRV_INPUT_MOTION_VECTORS              6
#define FSR2_BIND_SRV_INPUT_COLOR                       7
#define FSR2_BIND_SRV_INPUT_DEPTH                       8
#define FSR2_BIND_SRV_INPUT_EXPOSURE                    9

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_sample.h"
#include "fsr2/ffxm_fsr2_depth_clip.h"

// Arm's render targets (SV_TARGET0..1)
IMAGE2D_RW(rw_dilated_reactive_masks, rg8, 10);
#if FFXM_SHADER_QUALITY_OPT_TONEMAPPED_RGB_PREPARED_INPUT_COLOR
IMAGE2D_RW(rw_prepared_input_color, rgba8, 11);
#else
IMAGE2D_RW(rw_prepared_input_color, rgba16f, 11);
#endif

NUM_THREADS(8, 8, 1)
void main()
{
	NUE_ASR_FRAGMENT_PIXEL(uPixelCoord, RenderSize());
	DepthClipOutputs result = DepthClip(uPixelCoord);
	rw_dilated_reactive_masks[uPixelCoord] = result.fDilatedReactiveMasks;
	rw_prepared_input_color[uPixelCoord] = result.fTonemapped;
}
