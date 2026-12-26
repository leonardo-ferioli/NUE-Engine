# The draw cost benchmark (docs/GFX.md "Measuring the cost of a draw"). A project of its own: it builds nothing but NUE's bgfx, so that a build of an old commit is quick.
#   cmake -S tests/gfx/bench -B build/bench -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_C_COMPILER=clang-cl -DNUE_BGFX_CMAKE_DIR=<nue-bgfx>
#   cmake --build build/bench && copy build/bench/scene.dll old.dll        ... change something, build again ...
#   build/bench/draw_bench d3d11 old.dll build/bench/scene.dll
cmake_minimum_required(VERSION 3.22)
project(nue_draw_bench C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/NueBgfxSource.cmake")
# NUE's limits (cmake/NueGfx.cmake), and more programs than bgfx's default, as a game has
set(BGFX_CONFIG_MAX_TEXTURES 16384 CACHE STRING "" FORCE)
set(BGFX_CONFIG_MAX_VERTEX_BUFFERS 16384 CACHE STRING "" FORCE)
set(BGFX_CONFIG_MAX_INDEX_BUFFERS 16384 CACHE STRING "" FORCE)
set(BGFX_CONFIG_MAX_FRAME_BUFFERS 1024 CACHE STRING "" FORCE)
foreach(_off BGFX_BUILD_TOOLS BGFX_BUILD_EXAMPLES BGFX_CUSTOM_TARGETS BGFX_CONFIG_RENDERER_WEBGPU BGFX_CONFIG_VIDEO BGFX_INSTALL)
    set(${_off} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory("${NUE_BGFX_CMAKE_DIR}" bgfx_build EXCLUDE_FROM_ALL)
target_compile_definitions(bgfx PRIVATE BGFX_CONFIG_MAX_SHADERS=4096 BGFX_CONFIG_SORT_KEY_NUM_BITS_PROGRAM=11 BGFX_CONFIG_MAX_DYNAMIC_INDEX_BUFFERS=16384
    BGFX_CONFIG_MAX_DYNAMIC_VERTEX_BUFFERS=16384)
add_library(scene SHARED scene.cpp)
target_link_libraries(scene PRIVATE bgfx bx bimg)
add_executable(draw_bench main.cpp)
if(WIN32)
    target_link_libraries(scene PRIVATE d3dcompiler)
endif()
