# Tests of legacy_xone_audio. The *_windows ones compare with the sound of this Windows (they play only silence), or with what it answered (tests/legacy/xone/recorded.hpp).
file(GLOB NUE_XONE_AUDIO_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/test_*.cpp")
foreach(source IN LISTS NUE_XONE_AUDIO_TESTS)
    get_filename_component(name "${source}" NAME_WE)
    string(REPLACE "test_" "" name "${name}")
    add_executable(nue_test_legacy_xone_audio_${name} "${source}")
    target_include_directories(nue_test_legacy_xone_audio_${name} PRIVATE "${NUE_XONE_AUDIO_ROOT}/tests" "${NUE_XONE_AUDIO_ROOT}/tests/legacy/xone" "${NUE_XONE_AUDIO_ROOT}/src/legacy/xone"
        "${NUE_XONE_AUDIO_ROOT}/src/legacy/xone_audio" "${NUE_XONE_AUDIO_ROOT}/tests/audio")
    target_link_libraries(nue_test_legacy_xone_audio_${name} PRIVATE nue_legacy_xone_audio nue::audio)
    add_test(NAME nue_test_legacy_xone_audio_${name} COMMAND nue_test_legacy_xone_audio_${name})
    set_tests_properties(nue_test_legacy_xone_audio_${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endforeach()
