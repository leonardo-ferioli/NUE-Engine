# Tests that run recompiled code (nue_arm_guest_test, src/legacy/arm/cmake/modules.cmake). One folder per guest with a guest.cmake: whoever adds one touches nothing here.
file(GLOB guests CONFIGURE_DEPENDS "${NUE_ARM_TEST_FOLDER}/*/*/guest.cmake")
foreach(guest IN LISTS guests)
    get_filename_component(NUE_ARM_GUEST "${guest}" DIRECTORY)
    include("${guest}")
endforeach()

# The recompiler refuses, with an exit code other than 0, what it cannot read.
if(TARGET nue_arm_recomp)
    add_test(NAME nue_test_legacy_arm_missing_file COMMAND nue_arm_recomp "${NUE_ARM_TEST_FOLDER}/there_is_no_such_file.toml")
    set_tests_properties(nue_test_legacy_arm_missing_file PROPERTIES WILL_FAIL ON)
endif()
