# Shaders that neither this module nor its writer made: Microsoft's compiler wrote them and legacy_d3d11x translates them. Built where that layer is built, which is
# with any of the graphics modules; not when this module is alone.
if(TARGET nue_legacy_d3d11x)
    nue_ppc_test(nue_test_legacy_spirv_kit_translated "${folder}/translated/translated.cpp" "${folder}/translated/stress.cpp" LINK nue_legacy_spirv_kit nue_legacy_d3d11x)
    target_include_directories(nue_test_legacy_spirv_kit_translated PRIVATE "${folder}" "${CMAKE_CURRENT_SOURCE_DIR}" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/d3d11x")
endif()
