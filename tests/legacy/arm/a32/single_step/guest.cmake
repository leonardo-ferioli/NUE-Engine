# 2,880 recorded instructions, each a function of its own (generate.cpp), run on the recording. README.md is in suites/a32.
if(NOT TARGET nue_arm_tools)
    return()
endif()
include("${NUE_ARM_TEST_FOLDER}/suites/a32/suite.cmake")
set(cases "${NUE_ARM_TEST_FOLDER}/a32/third_party/singlesteptests/cases.bin")

add_library(nue_test_legacy_arm_a32_single_step_cases STATIC "${NUE_ARM_GUEST}/cases.cpp" "${NUE_ARM_GUEST}/asides.cpp")
nue_arm_options(nue_test_legacy_arm_a32_single_step_cases)
target_link_libraries(nue_test_legacy_arm_a32_single_step_cases PUBLIC nue_arm_suite)
add_executable(nue_test_legacy_arm_a32_single_step_generate "${NUE_ARM_GUEST}/generate.cpp")
nue_arm_options(nue_test_legacy_arm_a32_single_step_generate)
target_link_libraries(nue_test_legacy_arm_a32_single_step_generate PRIVATE nue_arm_tools nue_test_legacy_arm_a32_single_step_cases)

# nue_arm_single_step(<program> <files> [<fault>])
function(nue_arm_single_step name files)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${folder}")
    set(generated "${folder}/table.cpp")
    math(EXPR last "${files} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${folder}/code.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${generated}
        COMMAND nue_test_legacy_arm_a32_single_step_generate "${cases}" "${folder}" ${files} ${ARGN}
        DEPENDS nue_test_legacy_arm_a32_single_step_generate "${cases}"
        COMMENT "${name}: one function for each recorded instruction" VERBATIM)
    nue_arm_suite_code(${name}_code ${generated})
    nue_arm_suite_program(${name} SOURCES "${NUE_ARM_GUEST}/run.cpp" CODE ${name}_code LINK nue_test_legacy_arm_a32_single_step_cases)
endfunction()

nue_arm_single_step(nue_test_legacy_arm_a32_single_step 6)
nue_arm_suite_test(nue_test_legacy_arm_a32_single_step nue_test_legacy_arm_a32_single_step ARGUMENTS "${cases}" recompiled)
nue_arm_suite_test(nue_test_legacy_arm_a32_single_step_oracle nue_test_legacy_arm_a32_single_step ARGUMENTS "${cases}" oracle)
foreach(fault IN LISTS NUE_ARM_PLANT_FAULT)
    nue_arm_single_step(nue_test_legacy_arm_a32_single_step_fault_${fault} 1 ${fault})
    nue_arm_suite_test(nue_test_legacy_arm_a32_single_step_fault_${fault} nue_test_legacy_arm_a32_single_step_fault_${fault} FAILS ARGUMENTS "${cases}" planted)
endforeach()
