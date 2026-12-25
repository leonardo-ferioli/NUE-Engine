# XMA unit of the Xbox 360 module: synthetic streams (tests/audio/xma_writer.hpp), no game data. ctest name: nue_legacy_x360_xma_unit.
add_executable(nue_legacy_x360_xma_unit test_xma_unit.cpp)
target_link_libraries(nue_legacy_x360_xma_unit PRIVATE nue::legacy_x360_xma nue::audio)
target_include_directories(nue_legacy_x360_xma_unit PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../.." "${CMAKE_CURRENT_LIST_DIR}/../../audio")
add_test(NAME nue_legacy_x360_xma_unit COMMAND nue_legacy_x360_xma_unit)
set_tests_properties(nue_legacy_x360_xma_unit PROPERTIES TIMEOUT 120)
