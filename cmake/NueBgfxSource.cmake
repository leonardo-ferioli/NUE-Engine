# Which bgfx is compiled into NUE. One of the two, never both (docs/NUE_BGFX.md):
#   NUE_BGFX_FORK=OFF (default)  the submodule third_party/bgfx.cmake, patched at configure time by cmake/NueBgfxPatch.cmake
#   NUE_BGFX_FORK=ON             third_party/nue_bgfx, NUE's own bgfx: ordinary source of this repository, the patches are commits, plus the interface <bgfx/nue_d3d.h>
# Included by cmake/NueGfx.cmake and src/legacy/d3d9/CMakeLists.txt, whichever comes first. Sets NUE_BGFX_CMAKE_DIR: the folder that holds bgfx, bx, bimg and their build files.
include_guard(DIRECTORY)
get_filename_component(NUE_BGFX_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

option(NUE_BGFX_FORK "Build with NUE's own bgfx (third_party/nue_bgfx) instead of the bgfx.cmake submodule" OFF)

set(_nue_bgfx_submodule "${NUE_BGFX_REPO_ROOT}/third_party/bgfx.cmake")
set(_nue_bgfx_own "${NUE_BGFX_REPO_ROOT}/third_party/nue_bgfx")
if(NUE_BGFX_FORK)
    set(_nue_bgfx_wanted "${_nue_bgfx_own}")
else()
    set(_nue_bgfx_wanted "${_nue_bgfx_submodule}")
endif()
if(NOT DEFINED NUE_BGFX_CMAKE_DIR OR NUE_BGFX_CMAKE_DIR STREQUAL _nue_bgfx_submodule OR NUE_BGFX_CMAKE_DIR STREQUAL _nue_bgfx_own)
    # a build tree follows the option when it changes; a folder given by hand stays
    set(NUE_BGFX_CMAKE_DIR "${_nue_bgfx_wanted}" CACHE PATH "Folder with bgfx, bx, bimg and their build files" FORCE)
endif()
message(STATUS "nue: bgfx from ${NUE_BGFX_CMAKE_DIR}")

# Before add_subdirectory(NUE_BGFX_CMAKE_DIR): the submodule gets the patch, the fork needs nothing.
function(nue_bgfx_prepare)
    if(NOT NUE_BGFX_FORK)
        include("${NUE_BGFX_REPO_ROOT}/cmake/NueBgfxPatch.cmake")
        nue_bgfx_apply_patch("${NUE_BGFX_CMAKE_DIR}/bgfx" "${NUE_BGFX_REPO_ROOT}/third_party/patches/bgfx")
    endif()
endfunction()
