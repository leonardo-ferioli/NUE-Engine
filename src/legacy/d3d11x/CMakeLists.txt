# legacy_d3d11x: the Direct3D 11.X calls of a statically recompiled Xbox One game as a Level A library (plain C++ handles and spans). See docs/LEGACY_D3D11X.md.
# Added from the root CMakeLists.txt by -DNUE_WITH_LEGACY_D3D11X=ON. It has no dependency on a renderer: the adapter over NUE's bgfx is a target of its own.
#   dxbc/    reader of the compiled shaders       device/  device, contexts, command lists
#   spirv/   DXBC -> SPIR-V                       null/    the renderer of the tests
#   format/  formats and memory layouts
get_filename_component(NUE_D3D11X_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
file(GLOB NUE_D3D11X_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/dxbc/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/spirv/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/format/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/device/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/null/*.cpp")
add_library(nue_legacy_d3d11x STATIC ${NUE_D3D11X_SOURCES})
add_library(nue::legacy_d3d11x ALIAS nue_legacy_d3d11x)
target_include_directories(nue_legacy_d3d11x PUBLIC "$<BUILD_INTERFACE:${NUE_D3D11X_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_d3d11x PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_d3d11x PUBLIC nue::nue)
set_target_properties(nue_legacy_d3d11x PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(nue_legacy_d3d11x PRIVATE -Wall -Wextra)
endif()

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_d3d11x PROPERTIES EXPORT_NAME legacy_d3d11x)
    install(TARGETS nue_legacy_d3d11x EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_D3D11X_ROOT}/tests/legacy/d3d11x/CMakeLists.txt")
    add_subdirectory("${NUE_D3D11X_ROOT}/tests/legacy/d3d11x" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
