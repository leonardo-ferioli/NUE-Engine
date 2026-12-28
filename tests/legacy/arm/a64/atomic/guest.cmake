nue_arm_guest_test(nue_test_legacy_arm_a64_atomic GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" CASES counters bytes lock dekker order publish spin)
