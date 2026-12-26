# legacy_d3d11x: the Direct3D 11.X calls of a statically recompiled Xbox One game as a Level A library (plain C++ handles and spans). See docs/LEGACY_D3D11X.md.
# Added from the root CMakeLists.txt by -DNUE_WITH_LEGACY_D3D11X=ON. It has no dependency on a renderer: the adapter over NUE's bgfx is a target of its own.
#   dxbc/    reader of the compiled shaders       device/  device, contexts, command lists
#   spirv/   DXBC -> SPIR-V                       null/    the renderer of the tests
#   format/  formats and memory layouts           tiling/  textures as the console keeps them in memory
#   placed/  resources in memory chosen by the game
#   xone/    the console's interface: COM objects and exports for a title that runs on legacy_xone (a target of its own)

# Microsoft's <atomic> marks its functions with target("cx16"): without the flag clang never inlines them, and every atomic and shared_ptr operation is a call.
# All processors that run 64-bit Windows 8.1 or later have the instruction.
set(NUE_D3D11X_OPTIONS "")
if(NOT MSVC)
    list(APPEND NUE_D3D11X_OPTIONS -Wall -Wextra)
endif()
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
    list(APPEND NUE_D3D11X_OPTIONS -mcx16)
endif()

get_filename_component(NUE_D3D11X_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
file(GLOB NUE_D3D11X_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/dxbc/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/spirv/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/format/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/device/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/null/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/tiling/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/placed/*.cpp")
add_library(nue_legacy_d3d11x STATIC ${NUE_D3D11X_SOURCES})
add_library(nue::legacy_d3d11x ALIAS nue_legacy_d3d11x)
target_include_directories(nue_legacy_d3d11x PUBLIC "$<BUILD_INTERFACE:${NUE_D3D11X_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_d3d11x PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_d3d11x PUBLIC nue::nue)
set_target_properties(nue_legacy_d3d11x PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(nue_legacy_d3d11x PRIVATE ${NUE_D3D11X_OPTIONS})

# Output: the adapter over NUE's bgfx, the submodule third_party/nue_bgfx (docs/NUE_BGFX.md). Without the submodule it is left out, and NueBgfxSource.cmake says so.
include("${NUE_D3D11X_ROOT}/cmake/NueBgfxSource.cmake" OPTIONAL)
if(NUE_BGFX_CMAKE_DIR AND EXISTS "${NUE_BGFX_CMAKE_DIR}/bgfx/include/bgfx/nue_d3d.h")
    if(NOT TARGET bgfx)
        # As in cmake/NueGfx.cmake. The video decoder needs functions of Android 31, and NUE builds for 26.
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
    file(GLOB NUE_D3D11X_BGFX_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/bgfx/*.cpp")
    add_library(nue_legacy_d3d11x_bgfx STATIC ${NUE_D3D11X_BGFX_SOURCES})
    add_library(nue::legacy_d3d11x_bgfx ALIAS nue_legacy_d3d11x_bgfx)
    target_include_directories(nue_legacy_d3d11x_bgfx PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${NUE_BGFX_CMAKE_DIR}/bgfx/examples/common")
    target_link_libraries(nue_legacy_d3d11x_bgfx PUBLIC nue_legacy_d3d11x bgfx bx bimg)
    set_target_properties(nue_legacy_d3d11x_bgfx PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(nue_legacy_d3d11x_bgfx PRIVATE ${NUE_D3D11X_OPTIONS})
endif()

# The console's interface (d3d11_x.dll, xg_x.dll) over both: built when legacy_xone is. That layer may be added after this one, so it is linked by its target's name.
if(NUE_WITH_LEGACY_XONE OR TARGET nue_legacy_xone)
    file(GLOB NUE_D3D11X_XONE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/xone/*.cpp")
    add_library(nue_legacy_d3d11x_xone STATIC ${NUE_D3D11X_XONE_SOURCES})
    add_library(nue::legacy_d3d11x_xone ALIAS nue_legacy_d3d11x_xone)
    target_include_directories(nue_legacy_d3d11x_xone PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(nue_legacy_d3d11x_xone PUBLIC nue_legacy_d3d11x nue_legacy_xone)
    set_target_properties(nue_legacy_d3d11x_xone PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(nue_legacy_d3d11x_xone PRIVATE ${NUE_D3D11X_OPTIONS})
endif()

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_d3d11x PROPERTIES EXPORT_NAME legacy_d3d11x)
    install(TARGETS nue_legacy_d3d11x EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_D3D11X_ROOT}/tests/legacy/d3d11x/CMakeLists.txt")
    add_subdirectory("${NUE_D3D11X_ROOT}/tests/legacy/d3d11x" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
