# Dynarmic's tests of single 64-bit instructions as functions of a guest, recompiled: with the cumulative flags of floating point and without them, and with errors put into the
# code on purpose. README.md is in suites/a64.
if(NOT TARGET nue_arm_recomp)
    return()
endif()
include("${NUE_ARM_TEST_FOLDER}/suites/a64/suite.cmake")

# A function, so that its names are not those of the file that reads this one.
function(nue_arm_a64_known)
    set(name nue_test_legacy_arm_a64_known)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${folder}/code")
    add_library(${name}_cases STATIC "${NUE_ARM_GUEST}/cases.cpp")
    nue_arm_options(${name}_cases)
    add_executable(${name}_make "${NUE_ARM_GUEST}/guest.cpp")
    nue_arm_options(${name}_make)
    target_link_libraries(${name}_make PRIVATE ${name}_cases nue_arm_tools)

    file(CONFIGURE OUTPUT "${folder}/guest.toml" CONTENT "program = \"guest\"\nout = \"code\"\nfiles = 1\n" @ONLY)
    set(first "${folder}/code/guest.0.cpp")
    set(module "${folder}/code/guest.module.cpp")
    set(headers "${folder}/code/guest.h" "${folder}/code/guest_config.h")
    add_custom_command(OUTPUT "${first}" "${module}" ${headers}
        COMMAND ${name}_make "${folder}"
        COMMAND nue_arm_recomp "${folder}/guest.toml"
        COMMAND ${CMAKE_COMMAND} -E touch "${first}" "${module}" ${headers}         # the recompiler leaves unchanged files alone
        DEPENDS ${name}_make nue_arm_recomp "${folder}/guest.toml" COMMENT "${name}: recompiling Dynarmic's cases" VERBATIM)
    nue_arm_a64_suite_code(${name}_module "${module}" ${headers})

    foreach(status 0 1)
        set(suffix "")
        if(status)
            set(suffix _status)                                                     # keeps the cumulative flags of FPSR
        endif()
        nue_arm_a64_suite_code(${name}${suffix}_first "${first}")
        add_dependencies(${name}${suffix}_first ${name}_module)
        nue_arm_a64_suite_program(${name}${suffix} SOURCES "${NUE_ARM_GUEST}/run.cpp" CODE ${name}${suffix}_first ${name}_module INCLUDE "${folder}/code" LINK ${name}_cases nue_arm_tools)
        add_dependencies(${name}${suffix} ${name}_module)
        if(status)
            target_compile_definitions(${name}${suffix}_first PRIVATE A64_FLOAT_STATUS=1)
            target_compile_definitions(${name}${suffix} PRIVATE A64_FLOAT_STATUS=1)
        endif()
        nue_arm_a64_suite_test(${name}${suffix} ${name}${suffix} ARGUMENTS "${folder}")
    endforeach()

    foreach(fault IN LISTS NUE_ARM_A64_PLANT_FAULT)
        if(NOT fault MATCHES "^[236]$")                                             # the others show in traces: no case here begins with something in the upper half of its result
            continue()
        endif()
        set(broken "${folder}/code/fault_${fault}.cpp")
        add_custom_command(OUTPUT "${broken}" COMMAND nue_arm_a64_suite_plant ${fault} "${first}" "${broken}" DEPENDS nue_arm_a64_suite_plant "${first}"
            COMMENT "${name}: planting error ${fault}" VERBATIM)
        nue_arm_a64_suite_code(${name}_fault_${fault}_first "${broken}")
        add_dependencies(${name}_fault_${fault}_first ${name}_module)
        nue_arm_a64_suite_program(${name}_fault_${fault} SOURCES "${NUE_ARM_GUEST}/run.cpp" CODE ${name}_fault_${fault}_first ${name}_module INCLUDE "${folder}/code" LINK ${name}_cases nue_arm_tools)
        add_dependencies(${name}_fault_${fault} ${name}_module)
        nue_arm_a64_suite_test(${name}_fault_${fault} ${name}_fault_${fault} FAILS ARGUMENTS "${folder}")
    endforeach()
endfunction()
nue_arm_a64_known()
