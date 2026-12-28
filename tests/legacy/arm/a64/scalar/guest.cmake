# The words of cases.inc one function each, and functions written by hand for calls, returns, flags, relocation and system registers.
set(a64_cases scalar memory sequences flags calls returns relocate system)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND a64_cases native)                                                   # the same words on this machine's own processor
endif()
nue_arm_guest_test(nue_test_legacy_arm_a64_scalar GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" "${NUE_ARM_GUEST}/hand.cpp" "${NUE_ARM_GUEST}/native.cpp"
    OPTIONS "${NUE_ARM_GUEST}/options.toml" CASES ${a64_cases})

# The generator also writes a program with words that are no instructions: the recompiler fails, and says which and where.
if(TARGET nue_arm_recomp)
    set(a64_folder "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_arm_a64_scalar.guest")
    file(CONFIGURE OUTPUT "${a64_folder}/bad.toml" CONTENT "program = \"bad\"\nout = \"bad_code\"\n" @ONLY)
    set(says_unknown "bad_1000: no instruction at 1010 .C4001234.")
    set(says_reserved "bad_1000: no instruction at 1014 .11800000.")
    set(says_refused "bad_1000: refused: 1008 f8408421 .*: the base is written back and is the register that moves")
    foreach(what unknown reserved refused)
        add_test(NAME nue_test_legacy_arm_a64_bad_${what} COMMAND nue_arm_recomp "${a64_folder}/bad.toml")
        set_tests_properties(nue_test_legacy_arm_a64_bad_${what} PROPERTIES PASS_REGULAR_EXPRESSION "${says_${what}}" TIMEOUT 60 RESOURCE_LOCK a64_bad)
    endforeach()
    add_test(NAME nue_test_legacy_arm_a64_bad_fails COMMAND nue_arm_recomp "${a64_folder}/bad.toml")
    set_tests_properties(nue_test_legacy_arm_a64_bad_fails PROPERTIES WILL_FAIL ON TIMEOUT 60 RESOURCE_LOCK a64_bad)
endif()

include("${NUE_ARM_GUEST}/ways/ways.cmake")
