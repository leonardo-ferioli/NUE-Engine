# registers_as_locals for 32-bit code. The guests of the other folders, whose tests know nothing of it, have to do the same with their registers in local variables; the text
# of the pass has a test of its own (test_tool_locals.cpp). README.md: src/legacy/arm/tool/locals.
get_filename_component(NUE_ARM_TEST_FOLDER "${NUE_ARM_GUEST}/../.." ABSOLUTE)           # by its own place: another guest may have changed what the loop goes by
include("${NUE_ARM_TEST_FOLDER}/a32/locals/again.cmake")
set(a32_guests "${NUE_ARM_TEST_FOLDER}/a32")
set(a32_all "registers_as_locals = true")

nue_arm_again(nue_test_legacy_arm_a32_locals_first "${a32_guests}/first" "${a32_all}" PROGRAMS rom flat)
nue_arm_again(nue_test_legacy_arm_a32_locals_scalar "${a32_guests}/scalar" "${a32_all}" PROGRAMS v4 v5 v6 CASES v4 v5 v6)
nue_arm_again(nue_test_legacy_arm_a32_locals_scalar_few "${a32_guests}/scalar" "registers_as_locals = 2" PROGRAMS v4 v5 v6 CASES v4 v5 v6)
nue_arm_again(nue_test_legacy_arm_a32_locals_media "${a32_guests}/media" "${a32_all}" PROGRAMS armv6 CASES arithmetic exclusive counting state exceptions)
nue_arm_again(nue_test_legacy_arm_a32_locals_vfp "${a32_guests}/vfp" "${a32_all}" PROGRAMS arm11vfp CASES instructions functions)
nue_arm_again(nue_test_legacy_arm_a32_locals_switches "${a32_guests}/switches" "${a32_all}" PROGRAMS switches4 switches5)
nue_arm_again(nue_test_legacy_arm_a32_locals_pointers "${a32_guests}/pointers" "${a32_all}" PROGRAMS pointers4 pointers5)
nue_arm_again(nue_test_legacy_arm_a32_locals_overlay "${a32_guests}/overlay" "${a32_all}" PROGRAMS resident ov_one ov_two ov_part)

# Time that passes, interrupts that read and write registers in the middle of a loop, and places to come back to.
foreach(way loops_all blocks_none)
    string(REGEX REPLACE "_.*$" "" points "${way}")
    string(REGEX REPLACE "^.*_" "" landings "${way}")
    set(a32_lines "${a32_all}\nsafe_points = \"${points}\"\nlandings = \"${landings}\"")
    set(name nue_test_legacy_arm_a32_locals_flow_${way})
    nue_arm_again(${name} "${a32_guests}/flow" "${a32_lines}
cycles = { io_ends_block = 2 }
switch = [{ at = 0x0800000B, targets = [0x0800001D, 0x08000021, 0x08000025, 0x08000029] }, { at = 0x08000034, targets = [0x0800003C, 0x08000040, 0x08000044, 0x08000048] }]"
        PROGRAMS flow4 flow5)
    if(TARGET ${name})
        target_compile_definitions(${name} PRIVATE "FLOW_POINTS=\"${points}\"" "FLOW_LANDINGS=\"${landings}\"")
    endif()
    nue_arm_again(nue_test_legacy_arm_a32_locals_interrupt_${way} "${a32_guests}/interrupt" "${a32_lines}" PROGRAMS interrupt4 interrupt5)
endforeach()
foreach(landings auto all none)
    set(name nue_test_legacy_arm_a32_locals_landing_${landings})
    nue_arm_again(${name} "${a32_guests}/landing" "${a32_all}\nlandings = \"${landings}\"" PROGRAMS landing4 landing5)
    if(TARGET ${name})
        target_compile_definitions(${name} PRIVATE "LANDINGS=\"${landings}\"")
    endif()
endforeach()
nue_arm_again(nue_test_legacy_arm_a32_locals_returns "${a32_guests}/returns" "${a32_all}" PROGRAMS returns4 returns5)

# What it is worth: long loops in both ways. The time that ctest shows is the cost; the program prints it for each instruction.
nue_arm_pairs(nue_test_legacy_arm_a32_locals_speed "${a32_all}" GUEST "${NUE_ARM_GUEST}/speed_guest.cpp" TEST "${NUE_ARM_GUEST}/speed.cpp" PROGRAMS pages flat
    CASES integer_context integer_locals flat_context flat_locals float_context float_locals)

# The random functions of a32/random for the ARMv5TE, beside its interpreter. Their guest is written by that folder's program.
function(nue_arm_a32_locals_random)
    if(NOT TARGET nue_arm_recomp)
        return()
    endif()
    include("${NUE_ARM_TEST_FOLDER}/suites/a32/suite.cmake")
    set(name nue_test_legacy_arm_a32_locals_random)
    set(guest "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_arm_a32_random.guest")
    set(to "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${to}/code")
    file(CONFIGURE OUTPUT "${to}/random5.toml" CONTENT "program = \"${guest}/random5\"\nout = \"code\"\nfiles = 4\nmemory = \"pages\"\nregisters_as_locals = true\n" @ONLY)
    set(files "${to}/code/random5.module.cpp" "${to}/code/random5.h" "${to}/code/random5_config.h")
    foreach(n RANGE 3)
        list(APPEND files "${to}/code/random5.${n}.cpp")
    endforeach()
    add_custom_command(OUTPUT ${files}
        COMMAND nue_arm_recomp "${to}/random5.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${files}
        DEPENDS nue_arm_recomp "${guest}/random5/program.txt" "${to}/random5.toml"
        COMMENT "${name}: recompiling random5" VERBATIM)
    nue_arm_suite_code(${name}_code ${files})
    nue_arm_suite_program(${name} SOURCES "${NUE_ARM_TEST_FOLDER}/a32/random/run.cpp" CODE ${name}_code INCLUDE "${to}/code" LINK nue_test_legacy_arm_a32_random_guest nue_legacy_arm)
    target_compile_definitions(${name} PRIVATE RANDOM_PROGRAM=random5)
    add_dependencies(${name} ${name}_code)
    nue_arm_suite_test(${name} ${name} ARGUMENTS "${guest}")
endfunction()
nue_arm_a32_locals_random()

# Programs from a C++ compiler: the only ones here that keep to the calling convention, so that calls_change = "convention" is for them. a32/switches makes them, and its
# guest.cmake is read after this one.
function(nue_arm_a32_locals_compiled guest)
    set(NUE_ARM_TEST_FOLDER "${guest}/../../..")
    set(first nue_test_legacy_arm_a32_compiled)
    nue_arm_compiled_again(nue_test_legacy_arm_a32_locals_compiled ${first} "${guest}" compiled "registers_as_locals = true" v4t_arm_O2 v4t_thumb_Os v5te_arm_Os v5te_thumb_O2 v6k_arm_O2 v6k_thumb_Os)
    nue_arm_compiled_again(nue_test_legacy_arm_a32_locals_convention ${first} "${guest}" compiled "registers_as_locals = true\ncalls_change = \"convention\""
        v4t_arm_Os v4t_thumb_O2 v5te_arm_O2 v5te_thumb_Os v6k_arm_Os v6k_thumb_O2)
endfunction()
cmake_language(EVAL CODE "cmake_language(DEFER CALL nue_arm_a32_locals_compiled [[${a32_guests}/switches/compiled]])")
