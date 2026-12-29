# What the tests of the interpreter need besides the library. The guests are those of the recompiler's own tests, made in tests/legacy/mips (guests*.cmake): the module mips and its tests are always there before this
# one. test_guests_<x> runs every function of them both ways, test_run_<x> interprets the programs of the pipeline tests, test_coverage_<x> asks the recompiler what it can translate.
set(NUE_TEST_LINK_guests_r3000 nue_guest_pipeline_r3000 nue_guest_pipeline_iop)
set(NUE_TEST_LINK_guests_vr4300 nue_guest_pipeline_vr4300 nue_guest_fpu_vr4300)
set(NUE_TEST_LINK_guests_r5900 nue_guest_pipeline_r5900 nue_guest_ee_int nue_guest_ee_float nue_guest_ee_float_vu0)
set(NUE_TEST_LINK_guests_allegrex nue_guest_pipeline_allegrex nue_guest_fpu_allegrex nue_guest_allegrex)
set(NUE_TEST_LINK_guests_vfpu nue_guest_vfpu nue_guest_vfpu_flow)

set(NUE_TEST_LINK_run_r3000 nue_guest_pipeline_r3000)
set(NUE_TEST_LINK_run_others nue_guest_pipeline_iop nue_guest_pipeline_vr4300 nue_guest_pipeline_r5900 nue_guest_pipeline_unresolved nue_guest_pipeline_allegrex)

set(NUE_TEST_LINK_coverage_mips nue_mips_recomp_parts)
set(NUE_TEST_LINK_coverage_r5900 nue_mips_recomp_parts)
set(NUE_TEST_LINK_coverage_allegrex nue_mips_recomp_parts)
set(NUE_TEST_LINK_registers nue_mips_recomp_parts)

# And guests of its own (make_every.hpp): each instruction that the recompiler can translate, with registers and numbers at random, between others at random.
nue_mips_guest(every_r3000 MAKER make_every_r3000.cpp LINK nue_mips_recomp_parts)
nue_mips_guest(every_vr4300 MAKER make_every_vr4300.cpp LINK nue_mips_recomp_parts nue_test_mips_pipeline FILES 2)
nue_mips_guest(every_r5900 MAKER make_every_r5900.cpp LINK nue_mips_recomp_parts nue_test_mips_pipeline FILES 4)
nue_mips_guest(every_allegrex MAKER make_every_allegrex.cpp LINK nue_mips_recomp_parts FILES 4)
set(NUE_TEST_LINK_every_r3000 nue_guest_every_r3000)
set(NUE_TEST_LINK_every_vr4300 nue_guest_every_vr4300)
set(NUE_TEST_LINK_every_r5900 nue_guest_every_r5900)
set(NUE_TEST_LINK_every_allegrex nue_guest_every_allegrex)
