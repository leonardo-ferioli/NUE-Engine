# The guests are large (some two thousand functions), so their code is cut into four files that compile side by side.
nue_ppc_guest_test(nue_test_legacy_ppc_integer_750 GUEST "${CMAKE_CURRENT_LIST_DIR}/make_750.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" FILES 4 LINK nue_ppc_tools)
nue_ppc_guest_test(nue_test_legacy_ppc_integer_cell GUEST "${CMAKE_CURRENT_LIST_DIR}/make_cell.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/run.cpp" FILES 4 LINK nue_ppc_tools)
if(TARGET nue_ppc_tools)
    nue_ppc_test(nue_test_legacy_ppc_integer_coverage "${CMAKE_CURRENT_LIST_DIR}/coverage.cpp" LINK nue_ppc_tools)
endif()
