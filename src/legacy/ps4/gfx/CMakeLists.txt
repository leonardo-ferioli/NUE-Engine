# legacy_ps4_gfx: the graphics of a recompiled title. -DNUE_WITH_LEGACY_PS4_GFX=ON. See README.md.
#   nue_legacy_ps4_gcn   gcn/: the GPU's machine code read and written again as SPIR-V; no console in it      nue::legacy_ps4_gcn
#   nue_legacy_ps4_gfx   video/, driver/, pm4/, render/: libSceVideoOut, libSceGnmDriver, the command processor and what draws, over the Level B of Direct3D 11.X
include("${CMAKE_CURRENT_LIST_DIR}/../module.cmake")
file(GLOB_RECURSE NUE_PS4_GCN_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/gcn/*.cpp")
add_library(nue_legacy_ps4_gcn STATIC ${NUE_PS4_GCN_SOURCES})
add_library(nue::legacy_ps4_gcn ALIAS nue_legacy_ps4_gcn)
# the SPIR-V writer of the Direct3D 11.X layer (spirv/module.hpp) is inside that layer: docs/REQUESTS_PS4.md asks for a public place
target_include_directories(nue_legacy_ps4_gcn PUBLIC "$<BUILD_INTERFACE:${NUE_PS4_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${NUE_PS4_ROOT}/src/legacy/d3d11x")
target_compile_features(nue_legacy_ps4_gcn PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_ps4_gcn PUBLIC nue_legacy_d3d11x)
set_target_properties(nue_legacy_ps4_gcn PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NUE_INSTALL)
    set_target_properties(nue_legacy_ps4_gcn PROPERTIES EXPORT_NAME legacy_ps4_gcn)
    install(TARGETS nue_legacy_ps4_gcn EXPORT nueTargets ARCHIVE DESTINATION lib)
endif()
nue_ps4_module(gfx EXCLUDE gcn LIBRARIES nue_legacy_ps4_bridge nue_legacy_ps4_gcn nue_legacy_d3d11x)
