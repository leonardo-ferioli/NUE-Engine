// FSR 2 permutation: cs_fsr2_reconstruct_previous_depth.sc with HDR colour input and inverted depth (1 = near) (AMD's FFX_FSR2_OPTION_* permutation, as ffx_fsr2_dx12.cpp / ffx_fsr2_vk.cpp select it).
// Copyright (c) 2022-2023 Advanced Micro Devices, Inc. All rights reserved. MIT licence: src/upscale/fsr2/ffx/LICENSE.txt.
#define FFX_FSR2_OPTION_HDR_COLOR_INPUT 1
#define FFX_FSR2_OPTION_INVERTED_DEPTH 1
#include "cs_fsr2_reconstruct_previous_depth.sc"
