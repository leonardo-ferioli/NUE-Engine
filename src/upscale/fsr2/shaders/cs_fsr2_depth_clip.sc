// FSR 2 pass: depth clip and dilated reactive masks, prepared input colour (AMD ffx_fsr2_depth_clip_pass.hlsl as a bgfx compute shader).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#include "fsr2_pass.sh"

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
#define FSR2_BIND_UAV_DILATED_REACTIVE_MASKS            10
#define FSR2_BIND_UAV_PREPARED_INPUT_COLOR              11

#include "ffx_fsr2_callbacks_bgfx.h"
#include "ffx_fsr2_common.h"
#include "ffx_fsr2_sample.h"
#include "ffx_fsr2_depth_clip.h"

NUM_THREADS(8, 8, 1)
void main()
{
	DepthClip(FfxInt32x2(gl_GlobalInvocationID.xy));
}
