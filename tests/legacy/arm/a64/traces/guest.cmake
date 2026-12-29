# Each form of an instruction that VIXL recorded, as a function of its own (generate.cpp), on the recording. README.md is in suites/a64.
#
# The tree has 17 of the 1,396 forms that the processor knows. NUE_ARM_VIXL_TRACES, an environment variable or -D, names a copy of VIXL (or of its test/aarch64) at the commit
# of fetch.cmake: then all of them are built and run as well.
if(NOT TARGET nue_arm_tools)
    return()
endif()
include("${NUE_ARM_GUEST}/../../suites/a64/suite.cmake")
set(NUE_ARM_VIXL_TRACES "$ENV{NUE_ARM_VIXL_TRACES}" CACHE PATH "Tests of the ARM tests: a copy of VIXL, for its recordings of every instruction (tests/legacy/arm/a64/traces/fetch.cmake)")

add_library(nue_test_legacy_arm_a64_traces_driver STATIC "${NUE_ARM_GUEST}/traces.cpp")
nue_arm_options(nue_test_legacy_arm_a64_traces_driver)
target_include_directories(nue_test_legacy_arm_a64_traces_driver PUBLIC "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
target_link_libraries(nue_test_legacy_arm_a64_traces_driver PUBLIC nue_legacy_arm_a64)
add_executable(nue_test_legacy_arm_a64_traces_generate "${NUE_ARM_GUEST}/generate.cpp")
nue_arm_options(nue_test_legacy_arm_a64_traces_generate)
target_link_libraries(nue_test_legacy_arm_a64_traces_generate PRIVATE nue_arm_tools nue_test_legacy_arm_a64_traces_driver)

# nue_arm_a64_traces(<program> <recordings> <files> [<fault>])
function(nue_arm_a64_traces name recordings files)
    set(to "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${to}")
    set(generated "${to}/table.cpp")
    math(EXPR last "${files} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${to}/code.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${generated}
        COMMAND nue_test_legacy_arm_a64_traces_generate "${recordings}" "${to}" ${files} ${ARGN}
        DEPENDS nue_test_legacy_arm_a64_traces_generate "${recordings}"
        COMMENT "${name}: one function for each recorded instruction" VERBATIM)
    nue_arm_a64_suite_code(${name}_code ${generated})
    nue_arm_a64_suite_program(${name} SOURCES "${NUE_ARM_GUEST}/run.cpp" "${NUE_ARM_GUEST}/native.cpp" CODE ${name}_code LINK nue_test_legacy_arm_a64_traces_driver)
endfunction()

# The recompiled forms; the same with the flags of floating point kept, which is other code for every number (float_exact.h); and the words themselves on an ARM.
function(nue_arm_a64_traces_tests name recordings files)
    nue_arm_a64_traces(${name} "${recordings}" ${files})
    nue_arm_a64_suite_test(${name} ${name} ARGUMENTS "${recordings}" recompiled)
    nue_arm_a64_traces(${name}_status "${recordings}" ${files})
    target_compile_definitions(${name}_status_code PRIVATE A64_FLOAT_STATUS=1)
    nue_arm_a64_suite_test(${name}_status ${name}_status ARGUMENTS "${recordings}" recompiled)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        nue_arm_a64_suite_test(${name}_native ${name} ARGUMENTS "${recordings}" native)
    endif()
endfunction()

set(sample "${NUE_ARM_GUEST}/third_party/vixl/sample.bin")
nue_arm_a64_traces_tests(nue_test_legacy_arm_a64_traces "${sample}" 2)
set(faults ${NUE_ARM_A64_PLANT_FAULT})
list(FILTER faults INCLUDE REGEX "^[1-5]$")                                             # there is no sbc among the recordings
foreach(fault IN LISTS faults)
    nue_arm_a64_traces(nue_test_legacy_arm_a64_traces_fault_${fault} "${sample}" 1 ${fault})
    nue_arm_a64_suite_test(nue_test_legacy_arm_a64_traces_fault_${fault} nue_test_legacy_arm_a64_traces_fault_${fault} FAILS ARGUMENTS "${sample}" planted)
endforeach()

if(NOT NUE_ARM_VIXL_TRACES AND "$ENV{GITHUB_ACTIONS}" STREQUAL "true")                    # for one run: the workflow has no step for it yet
    execute_process(COMMAND ${CMAKE_COMMAND} "-DTO=${CMAKE_BINARY_DIR}/vixl" -P "${NUE_ARM_GUEST}/fetch.cmake" COMMAND_ERROR_IS_FATAL ANY)
    set(NUE_ARM_VIXL_TRACES "${CMAKE_BINARY_DIR}/vixl")
endif()
if(NUE_ARM_VIXL_TRACES)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    file(TO_CMAKE_PATH "${NUE_ARM_VIXL_TRACES}" vixl)
    if(NOT EXISTS "${vixl}/test-simulator-aarch64.cc")
        string(APPEND vixl "/test/aarch64")
    endif()
    if(NOT EXISTS "${vixl}/test-simulator-aarch64.cc")
        message(FATAL_ERROR "NUE_ARM_VIXL_TRACES (${NUE_ARM_VIXL_TRACES}) is no copy of VIXL: it has no test/aarch64/test-simulator-aarch64.cc")
    endif()
    set(everything "${CMAKE_CURRENT_BINARY_DIR}/vixl_traces.bin")
    add_custom_command(OUTPUT "${everything}"
        COMMAND ${Python3_EXECUTABLE} -B "${NUE_ARM_GUEST}/make_traces.py" "${vixl}" "${everything}"
        DEPENDS "${NUE_ARM_GUEST}/make_traces.py" "${NUE_ARM_GUEST}/words.py" "${vixl}/test-simulator-aarch64.cc"
        COMMENT "Reading VIXL's recordings" VERBATIM)
    nue_arm_a64_traces_tests(nue_test_legacy_arm_a64_traces_all "${everything}" 16)
    # So many there are: a script that read fewer would not be seen otherwise.
    foreach(way "" _status _native)
        if(TEST nue_test_legacy_arm_a64_traces_all${way})
            set_tests_properties(nue_test_legacy_arm_a64_traces_all${way} PROPERTIES PASS_REGULAR_EXPRESSION "1396 forms, 8248 words, 1728917 results right, 0 wrong in 0 forms")
        endif()
    endforeach()
endif()
