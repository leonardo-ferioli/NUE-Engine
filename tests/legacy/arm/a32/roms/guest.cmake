# Test images as recompiled programs. README.md is in suites/a32.
#   NUE_ARM_TEST_ROMS   a folder with arm.gba and thumb.gba of jsmolka/gba-tests, from the command line or the environment; fetch.cmake gets them. Without it their two tests are
#                       skipped, and the image of our own (own.hpp) is what runs.
if(NOT TARGET nue_arm_recomp)
    return()
endif()

# A function, so that its names are not those of the file that reads this one.
function(nue_arm_roms_suite)
    file(TO_CMAKE_PATH "$ENV{NUE_ARM_TEST_ROMS}" given)
    if(NOT given AND DEFINED ENV{GITHUB_ACTIONS})                                # for one run of the CI: the workflow is to do this
        set(given "${CMAKE_CURRENT_BINARY_DIR}/gba-tests")
        execute_process(COMMAND ${CMAKE_COMMAND} "-DTO=${given}" -P "${NUE_ARM_GUEST}/fetch.cmake")
    endif()
    set(NUE_ARM_TEST_ROMS "${given}" CACHE PATH "arm.gba and thumb.gba of jsmolka/gba-tests, for a test of the ARM recompiler (tests/legacy/arm/a32/roms/fetch.cmake)")
    set(programs rom_own rom_wrong)
    if(EXISTS "${NUE_ARM_TEST_ROMS}/arm.gba" AND EXISTS "${NUE_ARM_TEST_ROMS}/thumb.gba")
        list(APPEND programs rom_arm rom_thumb)
    elseif(NUE_ARM_TEST_ROMS)
        message(WARNING "NUE_ARM_TEST_ROMS: no arm.gba and thumb.gba in ${NUE_ARM_TEST_ROMS}")
    endif()
    set(name nue_test_legacy_arm_a32_roms)
    nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS ${programs} OPTIONS "${NUE_ARM_GUEST}/options.toml" CASES own wrong arm thumb)
    if("rom_arm" IN_LIST programs)
        target_compile_definitions(${name}_make PRIVATE "NUE_ARM_TEST_ROMS=\"${NUE_ARM_TEST_ROMS}\"")
        target_compile_definitions(${name} PRIVATE "NUE_ARM_TEST_ROMS=\"${NUE_ARM_TEST_ROMS}\"")
    endif()
endfunction()
nue_arm_roms_suite()
