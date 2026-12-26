# How the modules of the PowerPC consoles are declared and built. A module is a folder with a CMakeLists.txt of one call:
#
#   nue_ppc_part(ps3_audio LINK nue::audio)
#
# It makes the static library nue_legacy_ps3_audio (alias nue::legacy_ps3_audio) of every .cpp and .c below the folder, linked with the modules it needs, so whoever
# writes the module only adds files. While there are none it is an interface library with the module's headers. Folders named tool, tools and third_party are not part of it: a module names
# the third-party files it uses (THIRD_PARTY <files>) and its programs itself.
#
# Its tests are tests/legacy/ps3/audio/test_<x>.cpp: each one is a program and a test, nue_test_legacy_ps3_audio_<x>. A guests.cmake in that folder and a guest.cmake
# in each folder below it are read as well: there the tests with recompiled code are declared (nue_ppc_guest_test, below). NUE_PPC_TEST_FOLDER is the test folder.

get_filename_component(NUE_PPC_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)

# nue_ppc_module(<id> <folder below src/legacy> "<what it is>" [NEEDS <id>...]): the option NUE_WITH_LEGACY_<ID>, off by default. What a module needs is declared
# before it, and is built with it, without its tests.
macro(nue_ppc_module id folder what)
    cmake_parse_arguments(_m "" "" "NEEDS" ${ARGN})
    string(TOUPPER "${id}" _upper)
    option(NUE_WITH_LEGACY_${_upper} "${what}" OFF)
    list(APPEND NUE_PPC_MODULES ${id})
    set(NUE_PPC_FOLDER_${id} "${folder}")
    set(NUE_PPC_NEEDS_${id} ${_m_NEEDS})
endmacro()

# Adds the folders of the modules that are on, and of what they need. Direct3D 11.X (its Gpu interface is the renderer of the graphics modules) comes from the
# root file when its option is on, and from here when only a module of ours needs it.
macro(nue_ppc_add_modules)
    set(_wanted "")
    set(_reversed ${NUE_PPC_MODULES})
    list(REVERSE _reversed)
    foreach(_id IN LISTS _reversed)
        string(TOUPPER "${_id}" _upper)
        if(NUE_WITH_LEGACY_${_upper} OR _id IN_LIST _wanted)
            list(APPEND _wanted ${_id} ${NUE_PPC_NEEDS_${_id}})
        endif()
    endforeach()
    if(_wanted)
        if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
            message(FATAL_ERROR "The PowerPC consoles (src/legacy/ppc/consoles.cmake) need a 64-bit host")
        endif()
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR "The PowerPC consoles (src/legacy/ppc/consoles.cmake) need clang, as their recompiled code does (found ${CMAKE_CXX_COMPILER_ID})")
        endif()
    endif()
    if("d3d11x" IN_LIST _wanted AND NOT TARGET nue_legacy_d3d11x)
        nue_ppc_add_d3d11x()
    endif()
    foreach(_id IN LISTS NUE_PPC_MODULES)
        if(_id IN_LIST _wanted)
            string(TOUPPER "${_id}" _upper)
            set(NUE_PPC_TESTS ${NUE_WITH_LEGACY_${_upper}})
            add_subdirectory("${NUE_PPC_SOURCE_ROOT}/src/legacy/${NUE_PPC_FOLDER_${_id}}" "${CMAKE_BINARY_DIR}/src/legacy/${NUE_PPC_FOLDER_${_id}}")
        endif()
    endforeach()
endmacro()

function(nue_ppc_add_d3d11x)
    set(NUE_BUILD_TESTS OFF)
    set(NUE_INSTALL OFF)
    add_subdirectory("${NUE_PPC_SOURCE_ROOT}/src/legacy/d3d11x" "${CMAKE_BINARY_DIR}/src/legacy/d3d11x")
endfunction()

function(nue_ppc_options target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE -Wall -Wextra -fno-strict-aliasing -ffp-contract=off)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
        target_compile_options(${target} PRIVATE -msse4.1 -mcx16)
    endif()
endfunction()

function(nue_ppc_part id)
    cmake_parse_arguments(P "" "TESTS" "LINK;LINK_PRIVATE;THIRD_PARTY;THIRD_PARTY_INCLUDE" ${ARGN})
    set(target nue_legacy_${id})
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
    list(FILTER sources EXCLUDE REGEX "/(tool|tools|third_party)/")
    if(sources)
        add_library(${target} STATIC ${sources} ${P_THIRD_PARTY})
        set(scope PUBLIC)
        nue_ppc_options(${target})
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_include_directories(${target} SYSTEM PRIVATE ${P_THIRD_PARTY_INCLUDE})
        target_link_libraries(${target} PRIVATE ${P_LINK_PRIVATE})
        set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        if(P_THIRD_PARTY)
            set_source_files_properties(${P_THIRD_PARTY} PROPERTIES COMPILE_OPTIONS "-w")
        endif()
    else()
        add_library(${target} INTERFACE)
        set(scope INTERFACE)
    endif()
    add_library(nue::legacy_${id} ALIAS ${target})
    target_include_directories(${target} ${scope} "${NUE_PPC_SOURCE_ROOT}/include")
    target_compile_features(${target} ${scope} cxx_std_20)
    target_link_libraries(${target} ${scope} nue::nue ${P_LINK})
    foreach(need IN LISTS NUE_PPC_NEEDS_${id})                                  # what consoles.cmake says it stands on
        target_link_libraries(${target} ${scope} nue_legacy_${need})
    endforeach()

    if(NUE_BUILD_TESTS AND NUE_PPC_TESTS AND NOT ANDROID AND NOT IOS)
        if(NOT P_TESTS)
            string(REPLACE "_" "/" P_TESTS "${id}")
        endif()
        nue_ppc_tests(${id} "${NUE_PPC_SOURCE_ROOT}/tests/legacy/${P_TESTS}")
    endif()
endfunction()

# One program and one test per test_*.cpp of a folder. The programs see the module's own folder, tests/ and the folder itself. Further arguments: more libraries.
function(nue_ppc_tests id folder)
    file(GLOB tests CONFIGURE_DEPENDS "${folder}/test_*.cpp")
    foreach(source IN LISTS tests)
        get_filename_component(name "${source}" NAME_WE)
        string(REGEX REPLACE "^test_" "" name "${name}")
        nue_ppc_test(nue_test_legacy_${id}_${name} "${source}" LINK nue_legacy_${id} ${ARGN})
        target_include_directories(nue_test_legacy_${id}_${name} PRIVATE "${folder}" "${CMAKE_CURRENT_SOURCE_DIR}")
    endforeach()
    set(NUE_PPC_TEST_FOLDER "${folder}")
    set(NUE_PPC_TEST_ID "${id}")
    file(GLOB guests CONFIGURE_DEPENDS "${folder}/guests.cmake" "${folder}/*/guest.cmake")
    foreach(guest IN LISTS guests)
        include("${guest}")
    endforeach()
endfunction()

# A test program: exit code 0 passed, 77 skipped (it says why).
function(nue_ppc_test name)
    cmake_parse_arguments(T "" "" "LINK;ARGUMENTS" ${ARGN})
    add_executable(${name} ${T_UNPARSED_ARGUMENTS})
    nue_ppc_options(${name})
    target_include_directories(${name} PRIVATE "${NUE_PPC_SOURCE_ROOT}/tests")
    target_link_libraries(${name} PRIVATE ${T_LINK})
    add_test(NAME ${name} COMMAND ${name} ${T_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endfunction()

# A test that runs recompiled code, with a guest that the test itself makes:
#
#   nue_ppc_guest_test(<name> GUEST make_guest.cpp TEST guest_test.cpp [OPTIONS <file.toml>] [FILES <n>] [LINK <libraries>] [CASES <case>...])
#
# GUEST is a program that gets a folder and writes `program/` there (nue::legacy::ppc::save(), or the console's own file read back by its loader) for a program named
# "guest". It is recompiled with the options of OPTIONS (keys of [main] except program, out and files). TEST is compiled with the result (#include "guest.h") and
# called with that folder and, when there are CASES, with the case: one ctest each, <name>_<case>. It returns 0, or 77 for a skipped one.
function(nue_ppc_guest_test name)
    cmake_parse_arguments(G "" "GUEST;OPTIONS;FILES" "TEST;LINK;CASES" ${ARGN})
    if(NOT TARGET nue_ppc_recomp)
        return()
    endif()
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    file(MAKE_DIRECTORY "${folder}/code")
    set(options "")
    if(G_OPTIONS)
        file(READ "${G_OPTIONS}" options)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${G_OPTIONS}")
    endif()
    file(CONFIGURE OUTPUT "${folder}/recomp.toml" CONTENT "[main]\nprogram = \"program\"\nout = \"code\"\nfiles = ${G_FILES}\n${options}" @ONLY)
    add_executable(${name}_make "${G_GUEST}")
    nue_ppc_options(${name}_make)
    target_include_directories(${name}_make PRIVATE "${NUE_PPC_SOURCE_ROOT}/tests" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc")
    target_link_libraries(${name}_make PRIVATE nue_ppc_tools ${G_LINK})
    set(generated "${folder}/code/guest.module.cpp")
    math(EXPR last "${G_FILES} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${folder}/code/guest.${n}.cpp")
    endforeach()
    set(headers "${folder}/code/ppc_config.h" "${folder}/code/guest.h")
    add_custom_command(OUTPUT ${generated} ${headers}
        COMMAND ${name}_make "${folder}"
        COMMAND nue_ppc_recomp "${folder}/recomp.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} ${headers}      # the recompiler leaves unchanged files alone
        DEPENDS ${name}_make nue_ppc_recomp "${folder}/recomp.toml"
        COMMENT "${name}: recompiling its guest" VERBATIM)
    add_executable(${name} ${G_TEST} ${generated} ${headers})
    nue_ppc_options(${name})
    target_include_directories(${name} PRIVATE "${folder}/code" "${NUE_PPC_SOURCE_ROOT}/tests" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc" "${NUE_PPC_TEST_FOLDER}")
    target_link_libraries(${name} PRIVATE nue_legacy_ppc ${G_LINK})
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-Wno-unused-label;-Wno-unused-variable;-Wno-parentheses-equality;-Wno-unused-value")
    if(NOT G_CASES)
        add_test(NAME ${name} COMMAND ${name} "${folder}")
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
    foreach(case IN LISTS G_CASES)
        add_test(NAME ${name}_${case} COMMAND ${name} "${folder}" ${case})
        set_tests_properties(${name}_${case} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
endfunction()
