# Every scalar floating point instruction in every mode of FPCR, sequences of them, and functions written by hand. The second program is the same code compiled with
# A64_FLOAT_STATUS, which keeps the cumulative flags of FPSR.
set(a64_float_costs cost_nearest cost_flushing cost_directed cost_fused)          # long loops: the time that ctest shows is the cost
set(a64_cases known words sequences functions ${a64_float_costs})
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND a64_cases native)                                                   # the same words on this machine's own processor
endif()
set(a64_float_files "${NUE_ARM_GUEST}/run.cpp" "${NUE_ARM_GUEST}/hand.cpp" "${NUE_ARM_GUEST}/native.cpp")
nue_arm_guest_test(nue_test_legacy_arm_a64_float_guest GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST ${a64_float_files} OPTIONS "${NUE_ARM_GUEST}/options.toml" CASES ${a64_cases})
nue_arm_guest_test(nue_test_legacy_arm_a64_float_status GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST ${a64_float_files} OPTIONS "${NUE_ARM_GUEST}/options.toml" CASES known words sequences functions ${a64_float_costs})
if(TARGET nue_test_legacy_arm_a64_float_status)
    target_compile_definitions(nue_test_legacy_arm_a64_float_status PRIVATE A64_FLOAT_STATUS=1)
endif()
