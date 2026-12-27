# 3,500 random functions for each of the two processors, recompiled, beside an interpreter by others. README.md is in suites/a32.
if(NOT TARGET nue_arm_recomp)
    return()
endif()
include("${NUE_ARM_TEST_FOLDER}/suites/a32/suite.cmake")

# A function, so that its names are not those of the file that reads this one.
function(nue_arm_random_suite)
    set(name nue_test_legacy_arm_a32_random)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${folder}/code")
    add_library(${name}_guest STATIC "${NUE_ARM_GUEST}/program.cpp" "${NUE_ARM_GUEST}/control.cpp")
    nue_arm_options(${name}_guest)
    target_include_directories(${name}_guest PUBLIC "${NUE_ARM_SOURCE_ROOT}/tests" "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
    target_link_libraries(${name}_guest PUBLIC nue_arm_tools)
    add_executable(${name}_make "${NUE_ARM_GUEST}/make.cpp")
    nue_arm_options(${name}_make)
    target_link_libraries(${name}_make PRIVATE ${name}_guest)

    set(files 8)
    math(EXPR last "${files} - 1")
    add_custom_command(OUTPUT "${folder}/random4/program.txt" "${folder}/random5/program.txt"
        COMMAND ${name}_make "${folder}" DEPENDS ${name}_make COMMENT "${name}: making the guests" VERBATIM)
    foreach(program random4 random5)
        configure_file("${NUE_ARM_GUEST}/options.toml.in" "${folder}/${program}.toml" @ONLY)
        set(module "${folder}/code/${program}.module.cpp" "${folder}/code/${program}.h" "${folder}/code/${program}_config.h")
        set(code "")
        foreach(n RANGE ${last})
            list(APPEND code "${folder}/code/${program}.${n}.cpp")
        endforeach()
        add_custom_command(OUTPUT ${module} ${code}
            COMMAND nue_arm_recomp "${folder}/${program}.toml"
            COMMAND ${CMAKE_COMMAND} -E touch ${module} ${code}                     # the recompiler leaves unchanged files alone
            DEPENDS nue_arm_recomp "${folder}/random4/program.txt" "${folder}/random5/program.txt" "${folder}/${program}.toml"
            COMMENT "${name}: recompiling ${program}" VERBATIM)
        nue_arm_suite_program(${name}_${program} SOURCES "${NUE_ARM_GUEST}/run.cpp" GENERATED ${module} ${code} INCLUDE "${folder}/code" LINK ${name}_guest nue_legacy_arm)
        target_compile_definitions(${name}_${program} PRIVATE RANDOM_PROGRAM=${program})
        nue_arm_suite_test(${name}_${program} ${name}_${program} ARGUMENTS "${folder}")
    endforeach()

    # An error in the first file of the ARMv5TE's code, which has the sequences with branches: the others are compiled already, but objects of one target are not another's, so
    # this program has the first file alone, broken, and the rest as a library.
    set(faults ${NUE_ARM_PLANT_FAULT})
    list(FILTER faults EXCLUDE REGEX "^2$")                                         # there are no unaligned words in it
    if(faults)
        set(first "${folder}/code/random5.0.cpp")
        set(rest ${code})
        list(REMOVE_ITEM rest "${first}")
        add_library(${name}_rest OBJECT ${rest} "${folder}/code/random5.module.cpp")
        nue_arm_options(${name}_rest)
        target_include_directories(${name}_rest PRIVATE "${folder}/code")
        target_link_libraries(${name}_rest PRIVATE nue_legacy_arm)
    endif()
    foreach(fault IN LISTS faults)
        set(broken "${folder}/fault_${fault}.cpp")
        add_custom_command(OUTPUT "${broken}" COMMAND nue_arm_suite_plant ${fault} "${first}" "${broken}" DEPENDS nue_arm_suite_plant "${first}"
            COMMENT "${name}: planting error ${fault}" VERBATIM)
        nue_arm_suite_program(${name}_fault_${fault} SOURCES "${NUE_ARM_GUEST}/run.cpp" $<TARGET_OBJECTS:${name}_rest> GENERATED "${broken}" INCLUDE "${folder}/code" LINK ${name}_guest nue_legacy_arm)
        target_compile_definitions(${name}_fault_${fault} PRIVATE RANDOM_PROGRAM=random5)
        nue_arm_suite_test(${name}_fault_${fault} ${name}_fault_${fault} FAILS ARGUMENTS "${folder}" planted)
    endforeach()
endfunction()
nue_arm_random_suite()
