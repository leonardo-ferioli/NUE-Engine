# The tests of the interpreter that are more than one file. The others are test_<x>.cpp beside this one. README.md of src/legacy/arm_interp says what each checks.
set(NUE_ARM_FAMILY_TESTS "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")

# A test of the recompiler once more, with the interpreter in the place of what the recompiler would write (stand_in/stand_in.hpp):
#
#   nue_arm_interpreted(<name> GUEST <files>... TEST <files>... PROGRAMS <program>... [CASES <case>...] [DEFINITIONS <x>...] [LINK <libraries>...] [GUEST_LINK <libraries>...])
#
# GUEST is the program of that test that writes the folders of PROGRAMS, TEST the one that runs them; both are the recompiler's own files.
function(nue_arm_interpreted name)
    cmake_parse_arguments(I "" "" "GUEST;TEST;PROGRAMS;CASES;DEFINITIONS;LINK;GUEST_LINK" ${ARGN})
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${folder}/code")
    add_executable(${name}_make ${I_GUEST})
    nue_arm_options(${name}_make)
    target_include_directories(${name}_make PRIVATE "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_FAMILY_TESTS}")
    target_link_libraries(${name}_make PRIVATE nue_legacy_arm_program ${I_GUEST_LINK})

    set(written "")
    set(modules "")
    foreach(program IN LISTS I_PROGRAMS)
        list(APPEND written "${folder}/${program}/program.txt")
        file(CONFIGURE OUTPUT "${folder}/code/${program}.h"
            CONTENT "#pragma once\n#include \"nue_legacy/arm/a32/module.hpp\"\nextern nue::legacy::arm::A32Module ${program}_module;\n" @ONLY)
        string(APPEND modules "nue::legacy::arm::A32Module ${program}_module = stand_in::module(\"${program}\");\n")
    endforeach()
    file(CONFIGURE OUTPUT "${folder}/code/modules.cpp" CONTENT "#include \"stand_in/stand_in.hpp\"\n${modules}" @ONLY)
    add_custom_command(OUTPUT ${written} COMMAND ${name}_make "${folder}" DEPENDS ${name}_make COMMENT "${name}: making its guest" VERBATIM)

    add_executable(${name} ${I_TEST} "${folder}/code/modules.cpp" "${NUE_ARM_TEST_FOLDER}/stand_in/stand_in.cpp" ${written})
    nue_arm_options(${name})
    target_compile_options(${name} PRIVATE "SHELL:-include \"${NUE_ARM_TEST_FOLDER}/stand_in/stand_in.hpp\"")
    target_compile_definitions(${name} PRIVATE "STAND_IN_FOLDER=\"${folder}\"" ${I_DEFINITIONS})
    target_include_directories(${name} PRIVATE "${folder}/code" "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_FAMILY_TESTS}" "${NUE_ARM_TEST_FOLDER}")
    target_link_libraries(${name} PRIVATE nue_legacy_arm_interp ${I_LINK})
    if(NOT I_CASES)
        add_test(NAME ${name} COMMAND ${name} "${folder}")
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
    foreach(case IN LISTS I_CASES)
        add_test(NAME ${name}_${case} COMMAND ${name} "${folder}" ${case})
        set_tests_properties(${name}_${case} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
endfunction()

set(a32 "${NUE_ARM_FAMILY_TESTS}/a32")
# Cases that were worked out by hand: 203 of one or a few instructions, each condition after each kind of instruction, and what stops.
nue_arm_interpreted(nue_test_legacy_arm_interp_scalar GUEST "${a32}/scalar/guest.cpp" TEST "${a32}/scalar/run.cpp" PROGRAMS v4 v5 v6 CASES v4 v5 v6)
# The ARMv6 and VFP over the inputs of their second models. The media test has a fifth case, about hints and modes, that counts how much of the budget recompiled code leaves:
# test_state.cpp has that here.
nue_arm_interpreted(nue_test_legacy_arm_interp_media GUEST "${a32}/media/guest.cpp" TEST "${a32}/media/run.cpp" PROGRAMS armv6 CASES arithmetic exclusive counting exceptions)
nue_arm_interpreted(nue_test_legacy_arm_interp_vfp GUEST "${a32}/vfp/guest.cpp" TEST "${a32}/vfp/run.cpp" PROGRAMS arm11vfp CASES instructions functions)
# Every way that a function calls, returns and jumps, with an interrupt at every instruction and the host's stack dropped at most of them; and the cycles of whole functions.
nue_arm_interpreted(nue_test_legacy_arm_interp_flow GUEST "${a32}/flow/guest.cpp" TEST "${NUE_ARM_TEST_FOLDER}/flow/run.cpp" PROGRAMS flow4 flow5
    DEFINITIONS STAND_IN_COSTS "FLOW_POINTS=\"blocks\"" "FLOW_LANDINGS=\"all\"")
# setjmp, longjmp, frames that are thrown away, threads of the game's own scheduler with fibers and without, 100,000 times in the same piece of the host's stack.
foreach(landings auto all)
    nue_arm_interpreted(nue_test_legacy_arm_interp_landing_${landings} GUEST "${a32}/landing/guest.cpp" TEST "${a32}/landing/run.cpp" PROGRAMS landing4 landing5 DEFINITIONS "LANDINGS=\"${landings}\"")
endforeach()
nue_arm_interpreted(nue_test_legacy_arm_interp_interrupt GUEST "${NUE_ARM_TEST_FOLDER}/interrupt/guest.cpp" TEST "${a32}/interrupt/run.cpp" PROGRAMS interrupt4 interrupt5)

# Translated and interpreted functions of one program, in every mixture: here the recompiler does take part.
nue_arm_guest_test(nue_test_legacy_arm_interp_mixed GUEST "${a32}/landing/guest.cpp" TEST "${NUE_ARM_TEST_FOLDER}/mixed/run.cpp" PROGRAMS landing4 landing5
    OPTIONS "${NUE_ARM_TEST_FOLDER}/mixed/options.toml" LINK nue_legacy_arm_interp)

# The same functions translated and interpreted, by the clock.
nue_arm_guest_test(nue_test_legacy_arm_interp_speed GUEST "${NUE_ARM_TEST_FOLDER}/speed/guest.cpp" TEST "${NUE_ARM_TEST_FOLDER}/speed/run.cpp" PROGRAMS speed4 speed5 speed6
    LINK nue_legacy_arm_interp)

# The recorded instructions of an ARM7TDMI.
nue_arm_test(nue_test_legacy_arm_interp_recorded "${NUE_ARM_TEST_FOLDER}/recorded/run.cpp" "${a32}/single_step/cases.cpp" "${a32}/single_step/asides.cpp"
    "${NUE_ARM_FAMILY_TESTS}/suites/a32/state.cpp" LINK nue_legacy_arm_interp ARGUMENTS "${a32}/third_party/singlesteptests/cases.bin")

# Test images of the Game Boy Advance from their first instruction to their last, with nothing translated: one of our own, and arm.gba and thumb.gba of gba-tests where
# tests/legacy/arm/a32/roms/guest.cmake finds them.
nue_arm_test(nue_test_legacy_arm_interp_image "${NUE_ARM_TEST_FOLDER}/image/run.cpp" LINK nue_legacy_arm_interp)
file(TO_CMAKE_PATH "$ENV{NUE_ARM_TEST_ROMS}" given)
if(NOT given)
    set(given "${NUE_ARM_TEST_ROMS}")
endif()
if(EXISTS "${given}/arm.gba" AND EXISTS "${given}/thumb.gba")
    target_compile_definitions(nue_test_legacy_arm_interp_image PRIVATE "NUE_ARM_TEST_ROMS=\"${given}\"")
endif()

# With the recompiler beside it: which words are instructions, against its decoder; the way of a missed function back into it; and 7,600 random functions, against armajitto's
# interpreters.
if(TARGET nue_arm_tools)
    nue_arm_test(nue_test_legacy_arm_interp_decode "${NUE_ARM_TEST_FOLDER}/decode/run.cpp" LINK nue_legacy_arm_interp nue_arm_tools)
    nue_arm_test(nue_test_legacy_arm_interp_loop "${NUE_ARM_TEST_FOLDER}/loop/run.cpp" LINK nue_legacy_arm_interp nue_arm_tools)
    include("${NUE_ARM_FAMILY_TESTS}/suites/a32/suite.cmake")
    add_library(nue_test_legacy_arm_interp_random_guest STATIC "${a32}/random/program.cpp" "${a32}/random/control.cpp")
    nue_arm_options(nue_test_legacy_arm_interp_random_guest)
    target_include_directories(nue_test_legacy_arm_interp_random_guest PUBLIC "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_FAMILY_TESTS}")
    target_link_libraries(nue_test_legacy_arm_interp_random_guest PUBLIC nue_arm_tools)
    foreach(program random4 random5)
        nue_arm_interpreted(nue_test_legacy_arm_interp_${program} GUEST "${a32}/random/make.cpp" GUEST_LINK nue_test_legacy_arm_interp_random_guest TEST "${a32}/random/run.cpp"
            PROGRAMS ${program} DEFINITIONS RANDOM_PROGRAM=${program} LINK nue_test_legacy_arm_interp_random_guest nue_arm_suite)
    endforeach()
endif()
