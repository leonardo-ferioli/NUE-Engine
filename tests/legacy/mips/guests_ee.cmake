# The guest of the Emotion Engine's own whole-number instructions, and what its tests need besides: the folder with the console's records (ee_int_*.expected), and for ee_int_emit the parts of the tool.
nue_mips_guest(ee_int MAKER make_ee_int.cpp FILES 3)
add_library(nue_test_mips_ee_int INTERFACE)
target_compile_definitions(nue_test_mips_ee_int INTERFACE "NUE_EE_INT_RECORDS=\"${NUE_MIPS_TEST_REPOSITORY}/tests/legacy/mips\"")
set(NUE_TEST_LINK_ee_int nue_guest_ee_int nue_test_mips_ee_int)
set(NUE_TEST_LINK_ee_int_emit nue_mips_recomp_parts)
