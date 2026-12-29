# registers_as_locals and vectors_as_locals for 64-bit code. The guests of the other folders, whose tests know nothing of it, have to do the same with their registers in local
# variables; the text of the pass has a test of its own (test_tool_locals.cpp). README.md: src/legacy/arm/tool/locals.
get_filename_component(NUE_ARM_TEST_FOLDER "${NUE_ARM_GUEST}/../.." ABSOLUTE)           # by its own place: another guest may have changed what the loop goes by
include("${NUE_ARM_TEST_FOLDER}/a32/locals/again.cmake")
set(a64_guests "${NUE_ARM_TEST_FOLDER}/a64")
set(a64_usual "registers_as_locals = true\nvectors_as_locals = true")
set(a64_every "registers_as_locals = 32\nvectors_as_locals = 32")

nue_arm_again(nue_test_legacy_arm_a64_locals_first "${a64_guests}/first" "${a64_usual}")
nue_arm_again(nue_test_legacy_arm_a64_locals_scalar "${a64_guests}/scalar" "${a64_usual}" TEST run.cpp hand.cpp native.cpp CASES scalar memory sequences flags calls returns relocate system)
nue_arm_again(nue_test_legacy_arm_a64_locals_scalar_every "${a64_guests}/scalar" "${a64_every}" TEST run.cpp hand.cpp native.cpp CASES scalar memory sequences flags calls returns relocate system)
nue_arm_again(nue_test_legacy_arm_a64_locals_atomic "${a64_guests}/atomic" "${a64_every}" CASES counters bytes lock dekker order publish spin)
nue_arm_again(nue_test_legacy_arm_a64_locals_float "${a64_guests}/float" "${a64_every}" TEST run.cpp hand.cpp native.cpp CASES known words sequences functions cost_nearest cost_flushing cost_fused)
nue_arm_again(nue_test_legacy_arm_a64_locals_vector "${a64_guests}/vector" "${a64_every}" TEST run.cpp hand.cpp native.cpp LINK nue_arm_tools CASES integers numbers functions)
foreach(again landing tail switches gaps)
    nue_arm_again(nue_test_legacy_arm_a64_locals_${again} "${a64_guests}/${again}" "${a64_usual}")
endforeach()
nue_arm_again(nue_test_legacy_arm_a64_locals_plt "${a64_guests}/plt" "${a64_usual}" PROGRAMS title plugin)

# What it is worth: long loops in both ways. The time that ctest shows is the cost; the program prints it for each instruction.
nue_arm_pairs(nue_test_legacy_arm_a64_locals_speed "${a64_usual}" GUEST "${NUE_ARM_GUEST}/speed_guest.cpp" TEST "${NUE_ARM_GUEST}/speed.cpp" PROGRAMS loops
    CASES integer_context integer_locals float_context float_locals vector_context vector_locals)

# Programs from a C++ compiler: the only ones here that keep to the calling convention, so that calls_change = "convention" is for them. a64/switches makes them, and its
# guest.cmake is read after this one.
function(nue_arm_a64_locals_compiled guest)
    set(NUE_ARM_TEST_FOLDER "${guest}/../../..")
    set(first nue_test_legacy_arm_a64_compiled)
    nue_arm_compiled_again(nue_test_legacy_arm_a64_locals_compiled ${first} "${guest}" compiled64 "registers_as_locals = true\nvectors_as_locals = true" O0 O2 Os O2_words)
    nue_arm_compiled_again(nue_test_legacy_arm_a64_locals_convention ${first} "${guest}" compiled64 "registers_as_locals = 32\nvectors_as_locals = 32\ncalls_change = \"convention\"" O0 O1 O2 Os)
endfunction()
cmake_language(EVAL CODE "cmake_language(DEFER CALL nue_arm_a64_locals_compiled [[${a64_guests}/switches/compiled]])")

# The library of a64/compiled, which has been read already: what the clang of the build makes of thirteen files in C++, held against the same files compiled for this machine.
function(nue_arm_a64_locals_subjects goal lines)
    set(first nue_test_legacy_arm_a64_subjects)
    if(NOT TARGET ${first}_${goal}_code)
        return()                                                        # the compiler cannot make programs for an ARM: that folder has said so
    endif()
    set(name nue_test_legacy_arm_a64_locals_subjects_${goal})
    set(guest "${CMAKE_CURRENT_BINARY_DIR}/${first}_${goal}.guest")
    set(to "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${to}/code")
    file(CONFIGURE OUTPUT "${to}/subjects.toml" CONTENT "program = \"${guest}/subjects\"\nout = \"code\"\nfiles = 2\n${lines}\n" @ONLY)
    set(code "${to}/code/subjects.module.cpp" "${to}/code/subjects.0.cpp" "${to}/code/subjects.1.cpp")
    set(headers "${to}/code/subjects.h" "${to}/code/subjects_config.h")
    add_custom_command(OUTPUT ${code} ${headers}
        COMMAND nue_arm_recomp "${to}/subjects.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${code} ${headers}            # the recompiler leaves unchanged files alone
        DEPENDS nue_arm_recomp "${guest}/code/subjects.module.cpp" "${to}/subjects.toml" COMMENT "${name}: recompiling" VERBATIM)
    nue_arm_a64_suite_code(${name}_code ${code} ${headers})
    nue_arm_a64_suite_program(${name} SOURCES "${NUE_ARM_TEST_FOLDER}/a64/compiled/run.cpp" CODE ${name}_code INCLUDE "${to}/code" LINK ${first}_here)
    add_dependencies(${name} ${name}_code)
    nue_arm_a64_suite_test(${name} ${name} ARGUMENTS "${guest}/subjects.so")
endfunction()
nue_arm_a64_locals_subjects(O0 "${a64_usual}")
nue_arm_a64_locals_subjects(O2 "${a64_every}\ncalls_change = \"convention\"")
nue_arm_a64_locals_subjects(Oz "${a64_every}")
