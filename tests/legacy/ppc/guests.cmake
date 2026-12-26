# Tests that run recompiled code (nue_ppc_guest_test, src/legacy/ppc/cmake/modules.cmake). One folder per guest: whoever adds one adds a line to a file of its own,
# <folder>/guest.cmake, and nothing here.
nue_ppc_guest_test(nue_test_legacy_ppc_first_750 GUEST "${NUE_PPC_TEST_FOLDER}/first/guest_750.cpp" TEST "${NUE_PPC_TEST_FOLDER}/first/run.cpp")
nue_ppc_guest_test(nue_test_legacy_ppc_first_cell GUEST "${NUE_PPC_TEST_FOLDER}/first/guest_cell.cpp" TEST "${NUE_PPC_TEST_FOLDER}/first/run.cpp")
file(GLOB guests CONFIGURE_DEPENDS "${NUE_PPC_TEST_FOLDER}/*/guest.cmake")
foreach(guest IN LISTS guests)
    include("${guest}")
endforeach()

# The recompiler refuses, with an exit code other than 0, what it cannot read.
if(TARGET nue_ppc_recomp)
    add_test(NAME nue_test_legacy_ppc_missing_file COMMAND nue_ppc_recomp "${NUE_PPC_TEST_FOLDER}/there_is_no_such_file.toml")
    set_tests_properties(nue_test_legacy_ppc_missing_file PROPERTIES WILL_FAIL ON)
endif()
