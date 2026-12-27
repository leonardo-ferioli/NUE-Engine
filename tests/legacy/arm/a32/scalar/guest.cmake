nue_arm_guest_test(nue_test_legacy_arm_a32_scalar GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS v4 v5 v6 CASES v4 v5 v6)
if(TARGET nue_arm_tools)
    nue_arm_test(nue_test_legacy_arm_a32_text "${NUE_ARM_GUEST}/text.cpp" LINK nue_arm_tools)
endif()
