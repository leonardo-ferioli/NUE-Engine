# Every form of Advanced SIMD and crypto, and functions written by hand. The second program is the same code compiled with A64_FLOAT_STATUS, which keeps the cumulative
# flags of floating point. The tools are linked for their table of instructions: a word without a row cannot be in a guest.
set(a64_cases integers numbers functions)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND a64_cases native)                                                   # the same words on this machine's own processor
endif()
set(a64_vector_files "${NUE_ARM_GUEST}/run.cpp" "${NUE_ARM_GUEST}/hand.cpp" "${NUE_ARM_GUEST}/native.cpp")
nue_arm_guest_test(nue_test_legacy_arm_a64_vector_guest GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST ${a64_vector_files} OPTIONS "${NUE_ARM_GUEST}/options.toml" LINK nue_arm_tools CASES ${a64_cases})
nue_arm_guest_test(nue_test_legacy_arm_a64_vector_status GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST ${a64_vector_files} OPTIONS "${NUE_ARM_GUEST}/options.toml" LINK nue_arm_tools CASES numbers functions)
if(TARGET nue_test_legacy_arm_a64_vector_status)
    target_compile_definitions(nue_test_legacy_arm_a64_vector_status PRIVATE A64_FLOAT_STATUS=1)
endif()
