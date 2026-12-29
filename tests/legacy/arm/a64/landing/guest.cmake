# Jumps into the middle of functions that wait: an unwinder's, and longjmp's.
nue_arm_guest_test(nue_test_legacy_arm_a64_landing GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" OPTIONS "${NUE_ARM_GUEST}/options.toml")
