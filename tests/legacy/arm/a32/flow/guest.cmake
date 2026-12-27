nue_arm_test(nue_test_legacy_arm_a32_table_call "${NUE_ARM_GUEST}/table_call.cpp" LINK nue_legacy_arm_a32)
# The same two programs, recompiled with each way to let time pass and with and without landings: six tests that must agree.
foreach(points none loops blocks)
    foreach(landings none all)
        set(name nue_test_legacy_arm_a32_flow_${points}_${landings})
        # The two switches lie at the start of both programs, so that their addresses can be counted by hand.
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml" CONTENT
"safe_points = \"${points}\"
landings = \"${landings}\"
cycles = { io_ends_block = 2 }
switch = [{ at = 0x0800000B, targets = [0x0800001D, 0x08000021, 0x08000025, 0x08000029] }, { at = 0x08000034, targets = [0x0800003C, 0x08000040, 0x08000044, 0x08000048] }]
" @ONLY)
        nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS flow4 flow5 OPTIONS "${CMAKE_CURRENT_BINARY_DIR}/${name}.toml")
        if(TARGET ${name})
            target_compile_definitions(${name} PRIVATE "FLOW_POINTS=\"${points}\"" "FLOW_LANDINGS=\"${landings}\"")
        endif()
    endforeach()
endforeach()
