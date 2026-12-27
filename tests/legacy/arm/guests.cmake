# The tests of the family that are not a program each. Guests are declared by the guest.cmake of their folder (src/legacy/arm/cmake/modules.cmake).

# The recompiler refuses, with an exit code other than 0, what it cannot read.
if(TARGET nue_arm_recomp)
    add_test(NAME nue_test_legacy_arm_missing_file COMMAND nue_arm_recomp "${NUE_ARM_TEST_FOLDER}/there_is_no_such_file.toml")
    set_tests_properties(nue_test_legacy_arm_missing_file PROPERTIES WILL_FAIL ON)
endif()
