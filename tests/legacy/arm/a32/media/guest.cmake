nue_arm_guest_test(nue_test_legacy_arm_a32_media_guest GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS armv6 CASES arithmetic exclusive counting state exceptions)
