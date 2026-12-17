// Shared prelude of the Arm ASR compute passes (src/upscale/arm_asr): bgfx's compute header, then Arm's configuration for an HLSL GPU build: Arm's fp16 path
// (FFXM_HALF 1, as Arm ships it) for DXBC / DXIL, Arm's fp32 path for SPIR-V / Metal (see below).
// The FFXM_FSR2_OPTION_* defaults are set here: LDR colour, render-size motion vectors that are not jittered, standard (not inverted) depth, no sharpening
// inside accumulate (the accumulate wrapper skips the output store when RCAS follows, which is all Arm's FFXM_FSR2_OPTION_APPLY_SHARPENING changes), the
// Quality shader preset. The other .sc files define HDR_COLOR_INPUT, INVERTED_DEPTH or the Balanced / Performance preset first, only for the passes whose
// Arm code reads them; arm_asr.cpp picks them from the desc.
#include <bgfx_compute.sh>

// bgfx's HLSL header and Arm's ffxm_core_hlsl.h both define these helpers: Arm's definitions (and every call in Arm's code) get a distinct name.
#define packHalf2x16 ffx_packHalf2x16
#define unpackHalf2x16 ffx_unpackHalf2x16

// register(u<n>) from a macro holding n: bgfx's REGISTER pastes its argument unexpanded, this one expands it first.
#define NUE_ASR_REGISTER_(_type, _reg) register(_type ## _reg)
#define NUE_ASR_REGISTER(_type, _reg) NUE_ASR_REGISTER_(_type, _reg)

#define FFXM_GPU 1
#define FFXM_HLSL 1
#if BGFX_SHADER_LANGUAGE_SPIRV || BGFX_SHADER_LANGUAGE_METAL
// SPIR-V and Metal (shaderc makes Metal from SPIR-V) go through glslang's HLSL front end, which folds min16float / min16int into 32-bit types: Arm's paired
// fp32 / fp16 overloads then collide ("function already has a body"). With shaderc's 16-bit mode (float16_t) glslang rejects abs() on min16int in Arm's
// ffxm_core_hlsl.h instead. These profiles take Arm's fp32 path (FFXM_HALF 0). That path reads the temporal reactive factor from the history's alpha
// (ffxm_fsr2_reproject.h), which only the Quality preset stores there: the Balanced / Performance permutations are not built for these profiles.
#define FFXM_HALF 0
#else
#ifndef FFXM_HALF
#define FFXM_HALF 1
#endif // DXBC / DXIL: Arm's half types are min16float / min16int / min16uint (no FFXM_HLSL_6_2, no native 16-bit requirement)
#endif
#define FFXM_SPD_NO_WAVE_OPERATIONS 1   // ffxm_spd.h: shared memory instead of quad intrinsics (D3D11 / SM 5 has none)

#ifndef FFXM_FSR2_OPTION_HDR_COLOR_INPUT
#define FFXM_FSR2_OPTION_HDR_COLOR_INPUT 0
#endif
#ifndef FFXM_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS
#define FFXM_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS 1
#endif
#ifndef FFXM_FSR2_OPTION_JITTERED_MOTION_VECTORS
#define FFXM_FSR2_OPTION_JITTERED_MOTION_VECTORS 0
#endif
#ifndef FFXM_FSR2_OPTION_INVERTED_DEPTH
#define FFXM_FSR2_OPTION_INVERTED_DEPTH 0
#endif
#define FFXM_FSR2_OPTION_APPLY_SHARPENING 0
// Shader quality presets (Arm's README): Performance sets Balanced too, as Arm's host does (getPipelinePermutationFlags). Ultra Performance is not ported.
#ifndef FFXM_FSR2_OPTION_SHADER_OPT_BALANCED
#define FFXM_FSR2_OPTION_SHADER_OPT_BALANCED 0
#endif
#ifndef FFXM_FSR2_OPTION_SHADER_OPT_PERFORMANCE
#define FFXM_FSR2_OPTION_SHADER_OPT_PERFORMANCE 0
#endif
#define FFXM_FSR2_OPTION_SHADER_OPT_ULTRA_PERFORMANCE 0
#if !FFXM_HALF && (FFXM_FSR2_OPTION_SHADER_OPT_BALANCED || FFXM_FSR2_OPTION_SHADER_OPT_PERFORMANCE)
#error "Arm ASR: the Balanced / Performance presets need Arm's fp16 path (FFXM_HALF 1)"
#endif

// The pixel of a fragment pass of Arm's (SV_Position.xy of a full-screen triangle over `size`): one thread per pixel, threads past the edge do nothing.
#define NUE_ASR_FRAGMENT_PIXEL(_px, _size)                       \
    const FfxInt32x2 _px = FfxInt32x2(gl_GlobalInvocationID.xy); \
    if (any(FFXM_GREATER_THAN_EQUAL(_px, (_size)))) return
