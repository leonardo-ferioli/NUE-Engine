# The guests of the Emotion Engine's floating point (coprocessor 1) and of vector unit 0 in macro mode, and what their tests need besides: the folder with the console's records (ee_float_*.expected), and for
# ee_float_emit the parts of the tool.
nue_mips_guest(ee_float MAKER make_ee_float.cpp FILES 2)
nue_mips_guest(ee_float_vu0 MAKER make_ee_float_vu0.cpp LINK nue_test_mips_pipeline FILES 4)
add_library(nue_test_mips_ee_float INTERFACE)
target_compile_definitions(nue_test_mips_ee_float INTERFACE "NUE_EE_FLOAT_RECORDS=\"${NUE_MIPS_TEST_REPOSITORY}/tests/legacy/mips\"")
set(NUE_TEST_LINK_ee_float nue_guest_ee_float nue_test_mips_ee_float)
set(NUE_TEST_LINK_ee_float_vu0 nue_guest_ee_float_vu0 nue_test_mips_ee_float)
set(NUE_TEST_LINK_ee_float_unit nue_guest_ee_float_vu0 nue_test_mips_ee_float)
set(NUE_TEST_LINK_ee_float_ops nue_test_mips_ee_float)
set(NUE_TEST_LINK_ee_float_emit nue_mips_recomp_parts)
