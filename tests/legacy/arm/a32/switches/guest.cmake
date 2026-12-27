# Every form of a switch, found without help, recompiled and run, on the ARMv4T and on the ARMv5TE.
nue_arm_guest_test(nue_test_legacy_arm_a32_switches GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS switches4 switches5)
