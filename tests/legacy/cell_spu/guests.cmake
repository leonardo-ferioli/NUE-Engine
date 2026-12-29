# The tests of nue_spu_recomp: programs that make themselves, recompiled at build time, and run both ways. first/ is a small one to read; first/both_ways.hpp is the comparison.
if(TARGET nue_spu_recomp)
    set(here "${CMAKE_CURRENT_LIST_DIR}")
    nue_spu_guest_test(nue_test_legacy_cell_spu_first GUEST "${here}/first/make_guest.cpp" TEST "${here}/first/guest_test.cpp")
    nue_spu_guest_test(nue_test_legacy_cell_spu_flow GUEST "${here}/flow/make_guest.cpp" TEST "${here}/flow/guest_test.cpp" CONFIG "${here}/flow/guest.toml" FILES 2)
    nue_spu_guest_test(nue_test_legacy_cell_spu_compute GUEST "${here}/flow/compute_make.cpp" TEST "${here}/flow/compute_test.cpp" PROGRAMS quick flags exact)
    nue_spu_guest_test(nue_test_legacy_cell_spu_maze GUEST "${here}/flow/maze_make.cpp" TEST "${here}/flow/maze_test.cpp" PROGRAMS maze0 maze1 maze2 FILES 3)
    nue_spu_guest_test(nue_test_legacy_cell_spu_unresolved GUEST "${here}/flow/unresolved_make.cpp" TEST "${here}/flow/unresolved_test.cpp" CONFIG "${here}/flow/unresolved.toml")
    nue_spu_guest_test(nue_test_legacy_cell_spu_relocatable GUEST "${here}/relocatable/make_guest.cpp" TEST "${here}/relocatable/guest_test.cpp" CONFIG "${here}/relocatable/guest.toml" FILE guest.bin)
    nue_spu_guest_test(nue_test_legacy_cell_spu_dynamic GUEST "${here}/dynamic/make_guest.cpp" TEST "${here}/dynamic/guest_test.cpp" PROGRAMS main second)

    # What the analysis finds in programs of a few instructions, without any C++.
    nue_ppc_test(nue_test_legacy_cell_spu_analyse "${here}/flow/analyse.cpp" LINK nue_spu_tools)
    target_include_directories(nue_test_legacy_cell_spu_analyse PRIVATE "${here}")

    # nue_spu_translate(): a program more in a test that has one already, as the tests of the console do it.
    nue_spu_guest_test(nue_test_legacy_cell_spu_beside GUEST "${here}/first/beside_make.cpp" TEST "${here}/first/beside_test.cpp")
    nue_spu_translate(nue_test_legacy_cell_spu_beside "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_cell_spu_beside.guest" helper)

    # What the tool does not take: it says what and where, and its exit code is 1. Each case is a configuration that make.cpp writes.
    set(refuse_folder "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_cell_spu_refuse.guest")
    file(MAKE_DIRECTORY "${refuse_folder}")
    add_executable(nue_test_legacy_cell_spu_refuse_make "${here}/flow/refuse/make.cpp")
    nue_ppc_options(nue_test_legacy_cell_spu_refuse_make)
    target_include_directories(nue_test_legacy_cell_spu_refuse_make PRIVATE "${here}")
    target_link_libraries(nue_test_legacy_cell_spu_refuse_make PRIVATE nue_spu_tools)
    add_test(NAME nue_test_legacy_cell_spu_refuse_make COMMAND nue_test_legacy_cell_spu_refuse_make "${refuse_folder}")
    set_tests_properties(nue_test_legacy_cell_spu_refuse_make PROPERTIES FIXTURES_SETUP nue_spu_refuse)
    foreach(case_and_text
            "word=00104: no instruction: 0x00800000"
            "away=00100: a branch to 1F100, where the program has no code"
            "call_away=00104: a call to 1F104, where the program has no code"
            "runs_on=00104: the code runs on to 00108, where the program has none"
            "channel=00100: no instruction: rdch $3, $ch14"
            "missing=there is no file"
            "damaged=a damaged program file, or one for another processor"
            "ppu=a damaged program file, or one for another processor"
            "no_address=a raw image needs address"
            "two_addresses=this file has addresses of its own"
            "segment=segments: the file has 1, counted from 0"
            "large=does not lie in the local store"
            "entry=03000: the entry, where the program has no code"
            "bad_key=unknown option relocateable in [main]"
            "bad_value=wrong value for entry in [main]"
            "bad_name=wrong value for name in [main]"
            "bad_table=unknown table tables"
            "half_table=[[table]] needs at, and either labels or address and count"
            "no_branch=00100: [[table]] is for a branch to a register, and there is none"
            "no_file=[main] needs file and out")
        string(FIND "${case_and_text}" "=" cut)
        string(SUBSTRING "${case_and_text}" 0 ${cut} case)
        math(EXPR cut "${cut} + 1")
        string(SUBSTRING "${case_and_text}" ${cut} -1 expected)
        add_test(NAME nue_test_legacy_cell_spu_refuse_${case} COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:nue_spu_recomp> "-DCONFIG=${refuse_folder}/${case}.toml" "-DEXPECTED=${expected}"
            -P "${here}/flow/refuse/expect.cmake")
        set_tests_properties(nue_test_legacy_cell_spu_refuse_${case} PROPERTIES FIXTURES_REQUIRED nue_spu_refuse TIMEOUT 60)
    endforeach()
endif()
