# Ten million jumps from function to function, of each kind, on a stack that must not grow.
nue_arm_guest_test(nue_test_legacy_arm_a64_tail GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" OPTIONS "${NUE_ARM_GUEST}/options.toml")
