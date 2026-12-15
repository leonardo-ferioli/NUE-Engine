// Arm ASR permutation: cs_asr_reconstruct_previous_depth.sc with HDR colour input
// (Arm's FFXM_FSR2_OPTION_* permutation, as ffxm_fsr2.cpp getPipelinePermutationFlags selects it).
// Copyright (c) 2023 Advanced Micro Devices, Inc.; Copyright (c) 2024-2025 Arm Limited. MIT licence: src/upscale/arm_asr/ffxm/LICENSE.txt.
#define FFXM_FSR2_OPTION_HDR_COLOR_INPUT 1
#include "cs_asr_reconstruct_previous_depth.sc"
