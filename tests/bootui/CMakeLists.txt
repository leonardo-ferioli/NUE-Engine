# First-run windows tests (console only, no window and no graphics card: they read the rectangles of the layout).
# tests/bootui/test_<name>.cpp -> ctest name nue_bootui_test_<name>.
file(GLOB NUE_BOOTUI_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/test_*.cpp")
foreach(src IN LISTS NUE_BOOTUI_TEST_SOURCES)
    get_filename_component(name "${src}" NAME_WE)
    string(REGEX REPLACE "^test_" "" short "${name}")
    set(target nue_bootui_test_${short})
    add_executable(${target} "${src}")
    target_link_libraries(${target} PRIVATE nue::bootui)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/.." "${CMAKE_CURRENT_LIST_DIR}/../../src/bootui")
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES TIMEOUT 120 ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endforeach()

# The tables of the windows are written from the data of the README figures: the committed file must be what the script writes today.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME nue_bootui_tables_current
             COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_LIST_DIR}/../../tools/readme_assets/gen_bootui_tables.py" --check)
    set_tests_properties(nue_bootui_tables_current PROPERTIES TIMEOUT 60)
endif()
