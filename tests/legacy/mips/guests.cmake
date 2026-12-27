# The guests of the pipeline tests: one for each processor of the family, assembled by make_pipeline_<x>.cpp, translated by nue_mips_recomp and run by test_pipeline_<x>.cpp. Integer code only: the packages of the
# other groups of instructions have guests of their own (guests_<x>.cmake).
add_library(nue_test_mips_pipeline INTERFACE)                              # the runtime headers of the test's own (mips/pipeline_*.h)
target_include_directories(nue_test_mips_pipeline INTERFACE "${NUE_MIPS_TEST_REPOSITORY}/tests/legacy")

nue_mips_guest(pipeline_r3000 MAKER make_pipeline_r3000.cpp LINK nue_test_mips_pipeline FILES 2)
nue_mips_guest(pipeline_iop MAKER make_pipeline_iop.cpp)
nue_mips_guest(pipeline_vr4300 MAKER make_pipeline_vr4300.cpp LINK nue_test_mips_pipeline)
nue_mips_guest(pipeline_r5900 MAKER make_pipeline_r5900.cpp)
nue_mips_guest(pipeline_allegrex MAKER make_pipeline_allegrex.cpp FILES 3)
nue_mips_guest(pipeline_unresolved MAKER make_pipeline_r5900.cpp)
foreach(guest r3000 iop vr4300 r5900 allegrex unresolved)
    set(NUE_TEST_LINK_pipeline_${guest} nue_guest_pipeline_${guest})
endforeach()

# What the tool must refuse, with a message and an exit code. make_pipeline_r3000.cpp writes these programs beside its own.
set(refused "${CMAKE_CURRENT_BINARY_DIR}/guest_pipeline_r3000")
add_test(NAME nue_test_legacy_mips_tool_bad_word COMMAND nue_mips_recomp "${refused}/bad.toml")
set_tests_properties(nue_test_legacy_mips_tool_bad_word PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: failing because of the problems above")
add_test(NAME nue_test_legacy_mips_tool_branch_in_slot COMMAND nue_mips_recomp "${refused}/twice.toml")
set_tests_properties(nue_test_legacy_mips_tool_branch_in_slot PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: failing because of the problems above")
add_test(NAME nue_test_legacy_mips_tool_missing_file COMMAND nue_mips_recomp "${refused}/missing.toml")
set_tests_properties(nue_test_legacy_mips_tool_missing_file PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: unable to load the program: cannot open")
add_test(NAME nue_test_legacy_mips_tool_loose_code_with_checked_returns COMMAND nue_mips_recomp "${refused}/moving.toml")
set_tests_properties(nue_test_legacy_mips_tool_loose_code_with_checked_returns PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: the section .text can be loaded anywhere")
add_test(NAME nue_test_legacy_mips_tool_no_configuration COMMAND nue_mips_recomp "${refused}/there_is_none.toml")
set_tests_properties(nue_test_legacy_mips_tool_no_configuration PROPERTIES PASS_REGULAR_EXPRESSION "ERROR: cannot read the configuration")
# PASS_REGULAR_EXPRESSION does not look at the exit code: a build that goes on after a refusal would compile what the tool left.
add_test(NAME nue_test_legacy_mips_tool_exit_code COMMAND nue_mips_recomp "${refused}/bad.toml")
set_tests_properties(nue_test_legacy_mips_tool_exit_code PROPERTIES WILL_FAIL TRUE)
