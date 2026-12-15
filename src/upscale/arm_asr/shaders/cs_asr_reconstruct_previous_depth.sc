// Arm ASR pass: reconstruct the previous frame's nearest depth, dilate depth and motion vectors, compute the lock luma (Arm's fragment pass
// ffxm_fsr2_reconstruct_previous_depth_pass_fs.hlsl as a bgfx compute shader: one thread per render pixel; the render targets of Arm's pass are images).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#include "asr_pass.sh"

#define FSR2_BIND_SRV_INPUT_MOTION_VECTORS             0
#define FSR2_BIND_SRV_INPUT_DEPTH                      1
#define FSR2_BIND_SRV_INPUT_COLOR                      2
#define FSR2_BIND_SRV_INPUT_EXPOSURE                   3
#define FSR2_BIND_UAV_RECONSTRUCTED_PREV_NEAREST_DEPTH 4

#include "ffxm_fsr2_callbacks_bgfx.h"
#include "fsr2/ffxm_fsr2_common.h"
#include "fsr2/ffxm_fsr2_sample.h"
#include "fsr2/ffxm_fsr2_reconstruct_dilated_velocity_and_previous_depth.h"

// Arm's render targets (SV_TARGET0..2) in the formats of Arm's resource table
IMAGE2D_RW(rw_dilatedDepth, r32f, 5);
IMAGE2D_RW(rw_dilated_motion_vectors, rg16f, 6);
IMAGE2D_RW(rw_lock_input_luma, r16f, 7);

NUM_THREADS(8, 8, 1)
void main()
{
	NUE_ASR_FRAGMENT_PIXEL(uPixelCoord, RenderSize());
	ReconstructPrevDepthOutputs result = ReconstructAndDilate(uPixelCoord);
	rw_dilatedDepth[uPixelCoord] = result.fDepth;
	rw_dilated_motion_vectors[uPixelCoord] = result.fMotionVector;
	rw_lock_input_luma[uPixelCoord] = result.fLuma;
}
