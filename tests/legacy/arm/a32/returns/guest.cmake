# Functions that come back twice, not at all, or to somebody else: recompiled with the landings that the analysis finds by itself, and with all of them.
foreach(landings auto all)
    set(name nue_test_legacy_arm_a32_returns_${landings})
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml" CONTENT "landings = \"${landings}\"\n" @ONLY)
    nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS returns4 returns5 OPTIONS "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml")
endforeach()
