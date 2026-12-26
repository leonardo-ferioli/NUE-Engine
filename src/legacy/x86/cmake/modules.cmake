# How the modules of the x86 family are declared and built. A module is a folder with a CMakeLists.txt of one call:
#
#   nue_x86_part(xbox_audio LINK nue::audio)
#
# It makes the static library nue_legacy_xbox_audio (alias nue::legacy_xbox_audio) of every .cpp below the folder, linked with the modules it needs, so whoever writes
# the module only adds files. Folders named tool, tools and third_party are not part of it: a module names the third-party files it uses (THIRD_PARTY <files>) and its
# programs itself.
#
# Its tests are tests/legacy/xbox/audio/test_<x>.cpp: each one is a program and a test, nue_test_legacy_xbox_audio_<x>. Every <folder>/guest.cmake below that folder is
# read as well: there the tests with recompiled code are declared (nue_x86_guest_test, below), so whoever adds one adds a folder.
# The functions of this file follow those of src/legacy/ppc/cmake/modules.cmake.

get_filename_component(NUE_X86_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)

# nue_x86_module(<id> <folder below src/legacy> "<what it is>" [NEEDS <id>...]): the option NUE_WITH_LEGACY_<ID>, off by default. What a module needs is declared
# before it, and is built with it, without its tests.
macro(nue_x86_module id folder what)
    cmake_parse_arguments(_m "" "" "NEEDS" ${ARGN})
    string(TOUPPER "${id}" _upper)
    option(NUE_WITH_LEGACY_${_upper} "${what}" OFF)
    list(APPEND NUE_X86_MODULES ${id})
    set(NUE_X86_FOLDER_${id} "${folder}")
    set(NUE_X86_NEEDS_${id} ${_m_NEEDS})
endmacro()

# Adds the folders of the modules that are on, and of what they need. Direct3D 11.X (its Gpu interface is the renderer of the graphics) comes from the root file when
# its option is on, and from here when only a module of ours needs it.
macro(nue_x86_add_modules)
    set(_wanted "")
    set(_reversed ${NUE_X86_MODULES})
    list(REVERSE _reversed)
    foreach(_id IN LISTS _reversed)
        string(TOUPPER "${_id}" _upper)
        if(NUE_WITH_LEGACY_${_upper} OR _id IN_LIST _wanted)
            list(APPEND _wanted ${_id} ${NUE_X86_NEEDS_${_id}})
        endif()
    endforeach()
    if(_wanted)
        if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
            message(FATAL_ERROR "The x86 family (src/legacy/x86/consoles.cmake) needs a 64-bit host: the guest's 4 GiB are an arena in it")
        endif()
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR "The x86 family (src/legacy/x86/consoles.cmake) needs clang, as its recompiled code does (found ${CMAKE_CXX_COMPILER_ID})")
        endif()
    endif()
    if("d3d11x" IN_LIST _wanted AND NOT TARGET nue_legacy_d3d11x)
        nue_x86_add_d3d11x()
    endif()
    foreach(_id IN LISTS NUE_X86_MODULES)
        if(_id IN_LIST _wanted)
            string(TOUPPER "${_id}" _upper)
            set(NUE_X86_TESTS ${NUE_WITH_LEGACY_${_upper}})
            add_subdirectory("${NUE_X86_SOURCE_ROOT}/src/legacy/${NUE_X86_FOLDER_${_id}}" "${CMAKE_BINARY_DIR}/src/legacy/${NUE_X86_FOLDER_${_id}}")
        endif()
    endforeach()
    # A whole title: made by the test, unpacked, recompiled, loaded and run. With the system and whichever devices are on.
    if(NUE_BUILD_TESTS AND NUE_WITH_LEGACY_XBOX_SYSTEM AND NOT ANDROID AND NOT IOS)
        add_subdirectory("${NUE_X86_SOURCE_ROOT}/tests/legacy/xbox/title" "${CMAKE_BINARY_DIR}/tests/legacy/xbox/title")
    endif()
endmacro()

function(nue_x86_add_d3d11x)
    set(NUE_BUILD_TESTS OFF)
    set(NUE_INSTALL OFF)
    add_subdirectory("${NUE_X86_SOURCE_ROOT}/src/legacy/d3d11x" "${CMAKE_BINARY_DIR}/src/legacy/d3d11x")
endfunction()

# -fexceptions and -fno-strict-aliasing: control of the guest that does not nest crosses host functions as C++ exceptions, and guest memory has no C++ types.
# -ffp-contract=off: a multiply and an add joined into one instruction round once, and the processor of the console rounds twice.
function(nue_x86_options target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE -Wall -Wextra -fno-strict-aliasing -ffp-contract=off)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
        target_compile_options(${target} PRIVATE -msse4.1)
    endif()
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endfunction()

function(nue_x86_part id)
    cmake_parse_arguments(P "" "TESTS" "LINK;LINK_PRIVATE;THIRD_PARTY;THIRD_PARTY_INCLUDE" ${ARGN})
    set(target nue_legacy_${id})
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
    list(FILTER sources EXCLUDE REGEX "/(tool|tools|third_party)/")
    add_library(${target} STATIC ${sources} ${P_THIRD_PARTY})
    add_library(nue::legacy_${id} ALIAS ${target})
    nue_x86_options(${target})
    target_include_directories(${target} PUBLIC "${NUE_X86_SOURCE_ROOT}/include" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(${target} SYSTEM PRIVATE ${P_THIRD_PARTY_INCLUDE})
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_link_libraries(${target} PUBLIC nue::nue ${P_LINK} PRIVATE ${P_LINK_PRIVATE})
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(P_THIRD_PARTY)
        set_source_files_properties(${P_THIRD_PARTY} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
    foreach(need IN LISTS NUE_X86_NEEDS_${id})                                  # what consoles.cmake says it stands on
        target_link_libraries(${target} PUBLIC nue_legacy_${need})
    endforeach()

    if(NUE_BUILD_TESTS AND NUE_X86_TESTS AND NOT ANDROID AND NOT IOS)
        if(NOT P_TESTS)
            string(REPLACE "_" "/" P_TESTS "${id}")
        endif()
        nue_x86_tests(${id} "${NUE_X86_SOURCE_ROOT}/tests/legacy/${P_TESTS}")
    endif()
endfunction()

# One program and one test per test_*.cpp of a folder. The programs see the module's own folder, tests/ and the folder itself. Further arguments: more libraries.
function(nue_x86_tests id folder)
    file(GLOB tests CONFIGURE_DEPENDS "${folder}/test_*.cpp")
    foreach(source IN LISTS tests)
        get_filename_component(name "${source}" NAME_WE)
        string(REGEX REPLACE "^test_" "" name "${name}")
        nue_x86_test(nue_test_legacy_${id}_${name} "${source}" LINK nue_legacy_${id} ${ARGN})
        target_include_directories(nue_test_legacy_${id}_${name} PRIVATE "${folder}" "${CMAKE_CURRENT_SOURCE_DIR}")
    endforeach()
    file(GLOB guests CONFIGURE_DEPENDS "${folder}/*/guest.cmake")
    foreach(guest IN LISTS guests)
        get_filename_component(NUE_X86_GUEST_FOLDER "${guest}" DIRECTORY)
        include("${guest}")
    endforeach()
endfunction()

# A test program: exit code 0 passed, 77 skipped (it says why).
function(nue_x86_test name)
    cmake_parse_arguments(T "" "" "LINK;ARGUMENTS" ${ARGN})
    add_executable(${name} ${T_UNPARSED_ARGUMENTS})
    nue_x86_options(${name})
    target_include_directories(${name} PRIVATE "${NUE_X86_SOURCE_ROOT}/tests")
    target_link_libraries(${name} PRIVATE ${T_LINK})
    add_test(NAME ${name} COMMAND ${name} ${T_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endfunction()

# A test that runs recompiled code, with a guest that the test itself makes:
#
#   nue_x86_guest_test(<name> GUEST make_guest.cpp TEST run.cpp... [OPTIONS <file.toml>] [UNPACK] [FILES <n>] [LINK <libraries>] [CASES <case>...])
#
# GUEST is a program that gets a folder and writes `program/` there (nue::legacy::x86::save()) for a program named "guest"; with UNPACK it writes guest.xbe instead and
# nue_xbox_unpack makes the folder of it. It is recompiled with the options of OPTIONS (any table of the configuration; [main] is written here). TEST is compiled
# with the result (#include "guest.h") and called with that folder and, when there are CASES, with the case: one ctest each, <name>_<case>.
function(nue_x86_guest_test name)
    cmake_parse_arguments(G "UNPACK" "GUEST;OPTIONS;FILES" "TEST;LINK;CASES" ${ARGN})
    if(NOT TARGET nue_x86_recomp)
        return()
    endif()
    if(NOT G_FILES)
        set(G_FILES 1)
    endif()
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}_guest")                        # not ${name}: that is the program
    file(MAKE_DIRECTORY "${folder}/code")
    set(options "")
    if(G_OPTIONS)
        file(READ "${G_OPTIONS}" options)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${G_OPTIONS}")
    endif()
    file(CONFIGURE OUTPUT "${folder}/recomp.toml" CONTENT "[main]\nprogram = \"program\"\nout = \"code\"\nfiles = ${G_FILES}\ncomments = true\n\n${options}" @ONLY)
    add_executable(${name}_make "${G_GUEST}")
    nue_x86_options(${name}_make)
    target_include_directories(${name}_make PRIVATE "${NUE_X86_SOURCE_ROOT}/tests")
    target_link_libraries(${name}_make PRIVATE nue_x86_assembler nue_legacy_x86)
    set(unpack "")
    set(unpacker "")
    if(G_UNPACK)
        set(unpack COMMAND nue_xbox_unpack "${folder}/guest.xbe" "${folder}/program" guest)
        set(unpacker nue_xbox_unpack)
    endif()
    set(generated "${folder}/code/guest.module.cpp")
    math(EXPR last "${G_FILES} - 1")
    foreach(n RANGE ${last})
        list(APPEND generated "${folder}/code/guest.${n}.cpp")
    endforeach()
    set(headers "${folder}/code/x86_config.h" "${folder}/code/guest.h")
    add_custom_command(OUTPUT ${generated} ${headers}
        COMMAND ${name}_make "${folder}"
        ${unpack}
        COMMAND nue_x86_recomp "${folder}/recomp.toml"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated} ${headers}      # the recompiler leaves unchanged files alone
        DEPENDS ${name}_make nue_x86_recomp ${unpacker} "${folder}/recomp.toml"
        COMMENT "${name}: recompiling its guest" VERBATIM)
    add_executable(${name} ${G_TEST} ${generated} ${headers})
    nue_x86_options(${name})
    target_include_directories(${name} PRIVATE "${folder}/code" "${NUE_X86_SOURCE_ROOT}/tests" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${name} PRIVATE nue_legacy_x86 ${G_LINK})
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-Wno-unused;-Wno-unused-value;-Wno-parentheses-equality;-Wno-self-assign;-Wno-tautological-compare")
    if(NOT G_CASES)
        add_test(NAME ${name} COMMAND ${name} "${folder}")
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endif()
    foreach(case IN LISTS G_CASES)
        add_test(NAME ${name}_${case} COMMAND ${name} "${folder}" ${case})
        set_tests_properties(${name}_${case} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
endfunction()
