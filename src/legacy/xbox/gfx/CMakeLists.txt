# legacy_xbox_gfx: nue_legacy_xbox_gfx (static library). It draws through nue::d3d11x::Gpu, the renderer interface of Direct3D 11.X: NullGpu in tests, create_bgfx_gpu()
# for output (target nue::legacy_d3d11x_bgfx, which the host program links).
set(vsh "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nv2a_vsh_cpu")
nue_x86_part(xbox_gfx
    THIRD_PARTY "${vsh}/nv2a_vsh_cpu.c" "${vsh}/nv2a_vsh_disassembler.c" "${vsh}/nv2a_vsh_emulator.c" "${vsh}/nv2a_vsh_emulator_execution_state.c"
    THIRD_PARTY_INCLUDE "${vsh}")
target_include_directories(nue_legacy_xbox_gfx SYSTEM PUBLIC "$<BUILD_INTERFACE:${vsh}>")
