# The bgfx of NUE: the submodule third_party/nue_bgfx (https://github.com/leonardo-ferioli/nue-bgfx), with bgfx, bx, bimg, their build files and NUE's changes (docs/NUE_BGFX.md).
# Included by cmake/NueGfx.cmake and src/legacy/d3d9/CMakeLists.txt, whichever comes first. Sets NUE_BGFX_CMAKE_DIR: the root folder of nue-bgfx. Give another one only to work
# on nue-bgfx itself, from a checkout outside this tree; any other bgfx is refused.
include_guard(DIRECTORY)
get_filename_component(NUE_BGFX_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(NUE_BGFX_CMAKE_DIR "${NUE_BGFX_REPO_ROOT}/third_party/nue_bgfx" CACHE PATH "Root folder of nue-bgfx")
# An empty folder is not an error here: a module that can do without bgfx (legacy_d3d11x) includes this file too. NueGfx.cmake and legacy_d3d9 need it and say so.
if(NOT EXISTS "${NUE_BGFX_CMAKE_DIR}/bgfx/src/bgfx.cpp")
    message(STATUS "nue: no bgfx in ${NUE_BGFX_CMAKE_DIR}")
    return()
endif()
if(NOT EXISTS "${NUE_BGFX_CMAKE_DIR}/bgfx/include/bgfx/nue_native.h" OR NOT EXISTS "${NUE_BGFX_CMAKE_DIR}/nue/tests/tests.cmake")
    message(FATAL_ERROR "nue: ${NUE_BGFX_CMAKE_DIR} is not nue-bgfx. NUE builds no other bgfx: remove NUE_BGFX_CMAKE_DIR from the command line or the CMake cache (docs/NUE_BGFX.md)")
endif()
message(STATUS "nue: bgfx from ${NUE_BGFX_CMAKE_DIR}")
