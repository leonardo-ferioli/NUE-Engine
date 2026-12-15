// Shared prelude of the FSR 2 compute passes (src/upscale/fsr2): bgfx's compute header, then AMD's FidelityFX configuration for an HLSL GPU build without
// 16-bit types. The FFX_FSR2_OPTION_* defaults are set here: LDR colour, render-size motion vectors that are not jittered, standard (not inverted) depth, Lanczos
// reprojection by approximation. The *_hdr / *_inv / *_hdr_inv .sc files define HDR_COLOR_INPUT and / or INVERTED_DEPTH first, only for the passes whose AMD
// code reads those options (HDR: reconstruct, accumulate; inverted depth: reconstruct, depth clip, lock); fsr2.cpp picks them from the desc flags.
#include <bgfx_compute.sh>

// bgfx's HLSL header and AMD's ffx_core_hlsl.h both define these helpers: AMD's definitions (and every call in AMD's code) get a distinct name.
#define packHalf2x16 ffx_packHalf2x16
#define unpackHalf2x16 ffx_unpackHalf2x16

// register(u<n>) from a macro holding n: bgfx's REGISTER pastes its argument unexpanded, this one expands it first.
#define NUE_FSR2_REGISTER_(_type, _reg) register(_type ## _reg)
#define NUE_FSR2_REGISTER(_type, _reg) NUE_FSR2_REGISTER_(_type, _reg)

#define FFX_GPU 1
#define FFX_HLSL 1
#define FFX_HALF 0
#define SPD_NO_WAVE_OPERATIONS 1   // ffx_spd.h: shared memory instead of wave intrinsics (D3D11 / SM 5 has none)

#ifndef FFX_FSR2_OPTION_HDR_COLOR_INPUT
#define FFX_FSR2_OPTION_HDR_COLOR_INPUT 0
#endif
#ifndef FFX_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS
#define FFX_FSR2_OPTION_LOW_RESOLUTION_MOTION_VECTORS 1
#endif
#ifndef FFX_FSR2_OPTION_JITTERED_MOTION_VECTORS
#define FFX_FSR2_OPTION_JITTERED_MOTION_VECTORS 0
#endif
#ifndef FFX_FSR2_OPTION_INVERTED_DEPTH
#define FFX_FSR2_OPTION_INVERTED_DEPTH 0
#endif
#ifndef FFX_FSR2_OPTION_REPROJECT_USE_LANCZOS_TYPE
#define FFX_FSR2_OPTION_REPROJECT_USE_LANCZOS_TYPE 2
#endif
