# nue_legacy_raster_bgfx: raster::Device over NUE's bgfx, the submodule third_party/nue_bgfx (docs/NUE_BGFX.md). A module apart, so that the consoles and their tests build without a renderer.
get_property(NUE_RASTER_REPOSITORY GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
include("${NUE_RASTER_REPOSITORY}/cmake/NueBgfxSource.cmake")
if(NOT NUE_BGFX_CMAKE_DIR OR NOT EXISTS "${NUE_BGFX_CMAKE_DIR}/bgfx/include/bgfx/bgfx.h")
    message(FATAL_ERROR "NUE_WITH_LEGACY_RASTER_BGFX needs the submodule: git submodule update --init --depth 1 third_party/nue_bgfx")
endif()
if(NOT TARGET bgfx)
    # As in cmake/NueGfx.cmake: the limits of the engine's own module, and nothing but the library. The video decoder needs functions of Android 31, and NUE builds for 26.
    foreach(limit TEXTURES VERTEX_BUFFERS INDEX_BUFFERS)
        set(BGFX_CONFIG_MAX_${limit} 16384 CACHE STRING "" FORCE)
    endforeach()
    foreach(limit FRAME_BUFFERS VERTEX_LAYOUTS)
        set(BGFX_CONFIG_MAX_${limit} 1024 CACHE STRING "" FORCE)
    endforeach()
    foreach(option BGFX_BUILD_TOOLS BGFX_BUILD_EXAMPLES BGFX_INSTALL BGFX_CUSTOM_TARGETS BGFX_CONFIG_VIDEO BGFX_CONFIG_RENDERER_WEBGPU BX_AMALGAMATED)
        set(${option} OFF CACHE BOOL "" FORCE)
    endforeach()
    add_subdirectory("${NUE_BGFX_CMAKE_DIR}" "${CMAKE_BINARY_DIR}/bgfx_build" EXCLUDE_FROM_ALL)
endif()

# SPIRV-Cross (Apache-2.0), which bgfx carries: our SPIR-V as HLSL, GLSL and MSL. The Direct3D 9 layer builds the same files; under a name of its own this one is there whichever of the two comes first.
set(from "${NUE_BGFX_CMAKE_DIR}/bgfx/3rdparty/spirv-cross")
add_library(nue_legacy_raster_spirv_cross STATIC EXCLUDE_FROM_ALL "${from}/spirv_cfg.cpp" "${from}/spirv_cross.cpp" "${from}/spirv_cross_parsed_ir.cpp" "${from}/spirv_cross_util.cpp" "${from}/spirv_glsl.cpp"
    "${from}/spirv_hlsl.cpp" "${from}/spirv_msl.cpp" "${from}/spirv_parser.cpp")
target_include_directories(nue_legacy_raster_spirv_cross SYSTEM PUBLIC "${from}")
target_compile_features(nue_legacy_raster_spirv_cross PUBLIC cxx_std_17)
set_target_properties(nue_legacy_raster_spirv_cross PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(nue_legacy_raster_spirv_cross PRIVATE -w)
endif()

nue_legacy_module(raster_bgfx raster "bgfx" PUBLIC nue_legacy_raster PRIVATE bgfx bx bimg nue_legacy_raster_spirv_cross)
