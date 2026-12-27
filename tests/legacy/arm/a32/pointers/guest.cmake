# Functions that only pointers name. The recompiler is given two of eleven.
nue_arm_guest_test(nue_test_legacy_arm_a32_pointers GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS pointers4 pointers5)
