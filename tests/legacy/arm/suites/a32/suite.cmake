# What the three suites of the 32-bit recompiler share (README.md here): a32/single_step, a32/random and a32/roms include this file. Generated code is compiled with -O1 and in
# several files, because there is a lot of it and none of it runs long.
include_guard(GLOBAL)
set(NUE_ARM_SUITE_THIRD_PARTY "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm/a32/third_party" CACHE INTERNAL "")
set(NUE_ARM_PLANT_FAULT "1;2;3" CACHE STRING "Tests of the ARM tests: which errors (tests/legacy/arm/suites/a32/plant.hpp) are planted into generated code, one test each that has to fail")

# The common state, and armajitto's two interpreters behind oracle/oracle.hpp.
add_library(nue_arm_suite STATIC "${CMAKE_CURRENT_LIST_DIR}/state.cpp" "${CMAKE_CURRENT_LIST_DIR}/oracle/oracle.cpp" "${CMAKE_CURRENT_LIST_DIR}/oracle/v4t.cpp" "${CMAKE_CURRENT_LIST_DIR}/oracle/v5te.cpp")
nue_arm_options(nue_arm_suite)
target_include_directories(nue_arm_suite PUBLIC "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
target_include_directories(nue_arm_suite SYSTEM PRIVATE "${NUE_ARM_SUITE_THIRD_PARTY}" "${CMAKE_CURRENT_LIST_DIR}/oracle/stand_in")
target_link_libraries(nue_arm_suite PUBLIC nue_legacy_arm_a32)
# A function for each form of an instruction, two thousand of them: compiled as they are, for they run a few hundred thousand times and no more. Their assertions are about a
# pipeline that is not used here.
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/oracle/v4t.cpp" "${CMAKE_CURRENT_LIST_DIR}/oracle/v5te.cpp" PROPERTIES COMPILE_OPTIONS "-w;-O0;-UNDEBUG;-DNDEBUG")

if(TARGET nue_arm_tools)
    add_executable(nue_arm_suite_plant "${CMAKE_CURRENT_LIST_DIR}/plant.cpp")
    nue_arm_options(nue_arm_suite_plant)
    target_include_directories(nue_arm_suite_plant PRIVATE "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
endif()

# Generated code, for one program or for several: nue_arm_suite_code(<name> <files>...). An object library, whose headers lie beside its files.
function(nue_arm_suite_code name)
    add_library(${name} OBJECT ${ARGN})
    nue_arm_options(${name})
    list(GET ARGN 0 first)
    get_filename_component(beside "${first}" DIRECTORY)
    target_include_directories(${name} PRIVATE "${beside}")
    target_link_libraries(${name} PRIVATE nue_legacy_arm_a32)
    set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "-w;-O1")
endfunction()

# nue_arm_suite_program(<name> SOURCES <files>... CODE <object libraries>... [INCLUDE <folders>...] [LINK <libraries>...])
function(nue_arm_suite_program name)
    cmake_parse_arguments(P "" "" "SOURCES;CODE;INCLUDE;LINK" ${ARGN})
    set(objects "")
    foreach(code IN LISTS P_CODE)
        list(APPEND objects $<TARGET_OBJECTS:${code}>)
    endforeach()
    add_executable(${name} ${P_SOURCES} ${objects})
    nue_arm_options(${name})
    target_include_directories(${name} PRIVATE ${P_INCLUDE} "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
    target_link_libraries(${name} PRIVATE nue_arm_suite ${P_LINK})
endfunction()

# nue_arm_suite_test(<name> <program> [FAILS] ARGUMENTS <arguments>...)
function(nue_arm_suite_test name program)
    cmake_parse_arguments(T "FAILS" "" "ARGUMENTS" ${ARGN})
    add_test(NAME ${name} COMMAND ${program} ${T_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES TIMEOUT 120)
    if(T_FAILS)
        set_tests_properties(${name} PROPERTIES WILL_FAIL ON)
    else()
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endfunction()
