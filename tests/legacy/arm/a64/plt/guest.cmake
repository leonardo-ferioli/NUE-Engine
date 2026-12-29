# Two modules that call each other through address slots.
nue_arm_guest_test(nue_test_legacy_arm_a64_plt GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS title plugin OPTIONS "${NUE_ARM_GUEST}/options.toml")
