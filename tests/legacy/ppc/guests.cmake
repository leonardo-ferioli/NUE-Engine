# The recompiler refuses, with an exit code other than 0, what it cannot read. The tests that run recompiled code are in <folder>/guest.cmake.
if(TARGET nue_ppc_recomp)
    add_test(NAME nue_test_legacy_ppc_missing_file COMMAND nue_ppc_recomp "${NUE_PPC_TEST_FOLDER}/there_is_no_such_file.toml")
    set_tests_properties(nue_test_legacy_ppc_missing_file PROPERTIES WILL_FAIL ON)
endif()
