# Code that takes another's place in memory: a program that loads three overlays over each other, each of them a program for the recompiler.
nue_arm_guest_test(nue_test_legacy_arm_a32_overlay GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS resident ov_one ov_two ov_part OPTIONS "${NUE_ARM_GUEST}/options.toml")
