# Where test_records.cpp finds what a console answered: records_*.expected in this folder.
add_library(nue_test_ps2_vu_records INTERFACE)
target_compile_definitions(nue_test_ps2_vu_records INTERFACE "NUE_VU_RECORDS=\"${CMAKE_CURRENT_LIST_DIR}\"")
set(NUE_TEST_LINK_records nue_test_ps2_vu_records)
