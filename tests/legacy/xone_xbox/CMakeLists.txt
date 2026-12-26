# Tests of legacy_xone_xbox: the classes used as a title uses them, through their tables of functions. No window, null backend, a folder of their own for the saves.
file(GLOB NUE_XONE_XBOX_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/test_*.cpp")
foreach(source IN LISTS NUE_XONE_XBOX_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    string(REPLACE "test_" "" name "${name}")
    add_executable(nue_test_legacy_xone_xbox_${name} "${source}")
    target_include_directories(nue_test_legacy_xone_xbox_${name} PRIVATE "${NUE_XONE_XBOX_ROOT}/tests" "${NUE_XONE_XBOX_ROOT}/tests/legacy/xone" "${NUE_XONE_XBOX_ROOT}/src/legacy/xone"
        "${NUE_XONE_XBOX_ROOT}/src/legacy/xone_xbox" "${NUE_XONE_XBOX_ROOT}/src/core")
    target_link_libraries(nue_test_legacy_xone_xbox_${name} PRIVATE nue_legacy_xone_xbox)
    add_test(NAME nue_test_legacy_xone_xbox_${name} COMMAND nue_test_legacy_xone_xbox_${name})
    set_tests_properties(nue_test_legacy_xone_xbox_${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()
