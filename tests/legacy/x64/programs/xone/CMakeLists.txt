# The programs of the Xbox One layer (tests/legacy/xone/title: C, C++ exceptions through the C runtime's functions, the console's classes) by this recompiler.
# They ask for a console, so what runs is over that layer:
#   without NUE_WITH_LEGACY_XONE   nue_x64_xone_programs: their C++ is written and compiled. The recompiler says no to what it does not understand
#   with it                        nue_test_legacy_x64_programs_xone_{title,cxx,thrown,missing}: they run from their entry points, on the layer, and their
#                                  reports are compared with what the same programs wrote on Windows (tests/legacy/xone/title/*_expected.txt)
if(TARGET nue_xone_title)                                  # the layer's tests made them already
    get_target_property(_folder nue_xone_title BINARY_DIR)
    set(NUE_XONE_TITLE_DIR "${_folder}/title")
else()
    include("${NUE_X64_ROOT}/tests/legacy/xone/title/title.cmake")
endif()
if(NOT NUE_XONE_TITLE_DIR)
    message(STATUS "legacy_x64: the Xbox One programs are left out, their images cannot be made")
    return()
endif()

set(_code_folder "${CMAKE_CURRENT_BINARY_DIR}/code")
file(MAKE_DIRECTORY "${_code_folder}")
set(_all)
foreach(_program title.exe helper.dll missing.exe cxx.exe thrown.exe)
    get_filename_component(_name "${_program}" NAME_WE)
    nue_x64_recompile(_code ${_name} "${NUE_XONE_TITLE_DIR}/console/${_program}" "${_code_folder}"
                      CONFIG "${CMAKE_CURRENT_LIST_DIR}/../programs.toml" DEPENDS nue_xone_title)
    list(APPEND _all ${_code})
endforeach()
add_library(nue_x64_xone_programs STATIC ${_all})
add_dependencies(nue_x64_xone_programs nue_xone_title)
target_include_directories(nue_x64_xone_programs PUBLIC "${_code_folder}")
target_link_libraries(nue_x64_xone_programs PUBLIC nue_legacy_x64)
nue_x64_generated_options(nue_x64_xone_programs)

if(NOT TARGET nue_legacy_xone)
    return()
endif()
add_executable(nue_test_legacy_x64_programs_xone host.cpp)
target_include_directories(nue_test_legacy_x64_programs_xone PRIVATE "${NUE_X64_ROOT}/tests")
target_link_libraries(nue_test_legacy_x64_programs_xone PRIVATE nue_x64_xone_programs nue_legacy_xone)
target_compile_definitions(nue_test_legacy_x64_programs_xone PRIVATE
    "NUE_XONE_TITLE_DIR=\"${NUE_XONE_TITLE_DIR}/console\"" "NUE_XONE_EXPECTED=\"${NUE_X64_ROOT}/tests/legacy/xone/title\"")
foreach(_program title cxx thrown missing)
    add_test(NAME nue_test_legacy_x64_programs_xone_${_program} COMMAND nue_test_legacy_x64_programs_xone ${_program})
    set_tests_properties(nue_test_legacy_x64_programs_xone_${_program} PROPERTIES TIMEOUT 120)
endforeach()
