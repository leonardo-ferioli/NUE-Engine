# What the recompiler does not take: it says what and where, and its exit code is not 0. Each case is a configuration that make.cpp writes.
if(TARGET nue_ppc_recomp)
    set(refuse_folder "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_ppc_refuse.guest")
    file(MAKE_DIRECTORY "${refuse_folder}")
    add_executable(nue_test_legacy_ppc_refuse_make "${CMAKE_CURRENT_LIST_DIR}/make.cpp")
    nue_ppc_options(nue_test_legacy_ppc_refuse_make)
    target_include_directories(nue_test_legacy_ppc_refuse_make PRIVATE "${NUE_PPC_TEST_FOLDER}")
    target_link_libraries(nue_test_legacy_ppc_refuse_make PRIVATE nue_ppc_tools)
    add_test(NAME nue_test_legacy_ppc_refuse_make COMMAND nue_test_legacy_ppc_refuse_make "${refuse_folder}")
    set_tests_properties(nue_test_legacy_ppc_refuse_make PROPERTIES FIXTURES_SETUP nue_ppc_refuse)
    foreach(case_and_text
            "word=80003100: no instruction: 0x00000001"
            "wide=80003104: no instruction of gekko: ld r3, 8(r4)"
            "away=80003100: a branch to 80007000, where no function starts"
            "call_away=80003104: a call to 80007000, where no function starts"
            "counted=80003100: bcctr 16, 0: counting CTR, which holds the target, is an invalid form"
            "bad_key=unknown option pol_loops in [main]"
            "bad_function_key=unknown option adress in [[function]]"
            "bad_table=unknown table mian"
            "bad_value=wrong kind of value for files in [main]"
            "too_large=wrong kind of value for slow_above in [main]"
            "bad_entry=80003100: an entry at 80003200, which is not inside the function"
            "nothing=there is no program in")
        string(FIND "${case_and_text}" "=" cut)
        string(SUBSTRING "${case_and_text}" 0 ${cut} case)
        math(EXPR cut "${cut} + 1")
        string(SUBSTRING "${case_and_text}" ${cut} -1 expected)
        add_test(NAME nue_test_legacy_ppc_refuse_${case} COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:nue_ppc_recomp> "-DCONFIG=${refuse_folder}/${case}.toml" "-DEXPECTED=${expected}"
            -P "${CMAKE_CURRENT_LIST_DIR}/expect.cmake")
        set_tests_properties(nue_test_legacy_ppc_refuse_${case} PROPERTIES FIXTURES_REQUIRED nue_ppc_refuse TIMEOUT 60)
    endforeach()
    # The same problems with allow_unresolved: the code is made, and stops where it gets to them.
    nue_ppc_guest_test(nue_test_legacy_ppc_stops GUEST "${CMAKE_CURRENT_LIST_DIR}/stops_make.cpp" TEST "${CMAKE_CURRENT_LIST_DIR}/stops_run.cpp" OPTIONS "${CMAKE_CURRENT_LIST_DIR}/stops.toml")
endif()
