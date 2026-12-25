# Headless tests of legacy_d3d11x: one executable and one ctest entry per file. fixtures.inc holds our own shaders, compiled (shaders/make_fixtures.py).
# test_game_shaders reads a pack of real shaders named by the environment variable NUE_D3D11X_SHADER_PACK and is skipped without it: no game data is in the repository.
foreach(module format shaders context lists objects game_shaders)
    add_executable(nue_test_legacy_d3d11x_${module} "${CMAKE_CURRENT_LIST_DIR}/test_${module}.cpp")
    target_link_libraries(nue_test_legacy_d3d11x_${module} PRIVATE nue_legacy_d3d11x)
    target_include_directories(nue_test_legacy_d3d11x_${module} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/../..")
    add_test(NAME nue_test_legacy_d3d11x_${module} COMMAND nue_test_legacy_d3d11x_${module})
endforeach()
set_tests_properties(nue_test_legacy_d3d11x_game_shaders PROPERTIES SKIP_RETURN_CODE 77)
target_compile_definitions(nue_test_legacy_d3d11x_game_shaders PRIVATE _CRT_SECURE_NO_WARNINGS)   # getenv
