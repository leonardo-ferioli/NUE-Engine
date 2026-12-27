# test_ops.cpp once more, with the other forms of ops.h: SPU_EXACT_FLOAT, as a port may define it for its recompiled code; and on x86-64 with -mfma, where a sum of a product is one
# instruction of the host, as it always is on ARM64.
function(nue_spu_ops_variant name)
    nue_ppc_test(${name} "${NUE_PPC_TEST_FOLDER}/test_ops.cpp" LINK nue_legacy_cell_spu)
    target_include_directories(${name} PRIVATE "${NUE_PPC_TEST_FOLDER}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(${name} PRIVATE ${ARGN})
endfunction()
nue_spu_ops_variant(nue_test_legacy_cell_spu_ops_exact -DSPU_EXACT_FLOAT=1)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
    nue_spu_ops_variant(nue_test_legacy_cell_spu_ops_fused -mfma)
endif()
