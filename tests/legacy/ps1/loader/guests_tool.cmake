# test_tool.cpp runs nue_ps1_program: it gets its path. The tool is built with the module, and nue_legacy_everything has both.
add_library(nue_ps1_program_path INTERFACE)
target_compile_definitions(nue_ps1_program_path INTERFACE "NUE_PS1_PROGRAM=\"$<TARGET_FILE:nue_ps1_program>\"")
set(NUE_TEST_LINK_tool nue_ps1_program_path)
