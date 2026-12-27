# The guests of the PSP's own instructions: its additions for whole numbers, every instruction of the vector unit that calculates, and what its prefixes, loads, moves and branches do in a program.
nue_mips_guest(allegrex MAKER make_allegrex.cpp)
nue_mips_guest(vfpu MAKER make_vfpu.cpp FILES 8)
nue_mips_guest(vfpu_flow MAKER make_vfpu_flow.cpp FILES 2)
set(NUE_TEST_LINK_allegrex nue_guest_allegrex)
set(NUE_TEST_LINK_vfpu nue_guest_vfpu)
set(NUE_TEST_LINK_vfpu_flow nue_guest_vfpu_flow)
set(NUE_TEST_LINK_vfpu_emit nue_mips_recomp_parts)                         # the text that the tool writes
