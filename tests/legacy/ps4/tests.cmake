# nue_ps4_tests(<part> [LIBRARIES ...]): one test per tests/legacy/ps4/<part>/test_*.cpp, named nue_test_legacy_ps4_<part>_<file>, linked with the module it is of.
# tests/legacy/ps4/support has what they share: guest functions written by hand (guest.hpp).
function(nue_ps4_tests part)
    cmake_parse_arguments(PARSE_ARGV 1 _a "" "" "LIBRARIES")
    file(GLOB _sources CONFIGURE_DEPENDS "${NUE_PS4_ROOT}/tests/legacy/ps4/${part}/test_*.cpp")
    foreach(_source IN LISTS _sources)
        get_filename_component(_name "${_source}" NAME_WE)
        string(REPLACE "test_" "" _name "${_name}")
        set(_target nue_test_legacy_ps4_${part}_${_name})
        add_executable(${_target} "${_source}")
        # the module's own folder is on the path: a test may look at its insides
        target_include_directories(${_target} PRIVATE "${NUE_PS4_ROOT}/tests" "${NUE_PS4_ROOT}/tests/legacy/ps4" "${NUE_PS4_ROOT}/src/legacy/ps4/${part}")
        target_link_libraries(${_target} PRIVATE nue_legacy_ps4_${part} ${_a_LIBRARIES})
        add_test(NAME ${_target} COMMAND ${_target})
        set_tests_properties(${_target} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
endfunction()
