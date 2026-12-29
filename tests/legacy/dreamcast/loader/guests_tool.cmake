# test_tool.cpp runs the program nue_dreamcast_program.
if(NOT TARGET nue_dreamcast_tool_place)
    add_library(nue_dreamcast_tool_place INTERFACE)
    target_compile_definitions(nue_dreamcast_tool_place INTERFACE "NUE_DREAMCAST_PROGRAM=\"$<TARGET_FILE:nue_dreamcast_program>\"")
endif()
set(NUE_TEST_LINK_tool nue_dreamcast_tool_place)
