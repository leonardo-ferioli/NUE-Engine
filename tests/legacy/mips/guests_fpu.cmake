# The guests of the floating point of the Nintendo 64 and the PSP: every instruction of coprocessor 1 as a function of its own, and functions that use several.
nue_mips_guest(fpu_vr4300 MAKER make_fpu_vr4300.cpp LINK nue_test_mips_pipeline FILES 2)
nue_mips_guest(fpu_allegrex MAKER make_fpu_allegrex.cpp)
set(NUE_TEST_LINK_fpu_vr4300 nue_guest_fpu_vr4300)
set(NUE_TEST_LINK_fpu_allegrex nue_guest_fpu_allegrex)
set(NUE_TEST_LINK_fpu_emit nue_mips_recomp_parts)                          # the text that the tool writes
