# setjmp, longjmp, frames that are thrown away and threads that the game switches, for ever in the same piece of the host's stack: with the landings that the analysis finds,
# with all of them, and with none, when it has to stop and say which one is missing.
foreach(landings auto all none)
    set(name nue_test_legacy_arm_a32_landing_${landings})
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml" CONTENT "landings = \"${landings}\"\n" @ONLY)
    nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS landing4 landing5 OPTIONS "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml")
    if(TARGET ${name})
        target_compile_definitions(${name} PRIVATE "LANDINGS=\"${landings}\"")
    endif()
endforeach()
