# legacy_x64: code of the x86-64 consoles (PlayStation 4; Xbox One by request, docs/REQUESTS_X64.md) translated to C++. See README.md; origin and licences of what is not
# ours: docs/THIRD_PARTY_X64.md.
#   nue_legacy_x64    run time: the table of addresses, entering the guest, the processor           static library, nue::legacy_x64, every 64-bit host
#   nue_x64_recomp    command line tool: executable + TOML -> C++                                   development machine only, with NUE_WITH_LEGACY_X64
# Folders: runtime/ (the library); image/ (readers of executables), analyse/ (functions, blocks, jump tables, flags), recomp/ (the emitter, one file per family of
# instructions); third_party/zydis, third_party/zycore (tool and tests only: never in a game).
get_filename_component(NUE_X64_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(NUE_X64_DIR "${CMAKE_CURRENT_LIST_DIR}")

# ---- run time
file(GLOB NUE_X64_RUNTIME CONFIGURE_DEPENDS "${NUE_X64_DIR}/runtime/*.cpp")
add_library(nue_legacy_x64 STATIC ${NUE_X64_RUNTIME})
add_library(nue::legacy_x64 ALIAS nue_legacy_x64)
# include/nue_legacy/x64 itself is on the path too: generated code says #include "x64_context.h"
target_include_directories(nue_legacy_x64 PUBLIC "$<BUILD_INTERFACE:${NUE_X64_ROOT}/include>" "$<BUILD_INTERFACE:${NUE_X64_ROOT}/include/nue_legacy/x64>")
# simde: the vector instructions of the generated code on hosts that are not x86. One copy in the tree, the Xbox 360 module's (docs/REQUESTS_X64.md asks for a common place).
target_include_directories(nue_legacy_x64 SYSTEM PUBLIC "$<BUILD_INTERFACE:${NUE_X64_ROOT}/src/legacy/x360/third_party/simde>")
target_compile_features(nue_legacy_x64 PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_x64 PUBLIC nue::nue)
set_target_properties(nue_legacy_x64 PROPERTIES POSITION_INDEPENDENT_CODE ON)
include("${NUE_X64_DIR}/third_party/softfloat/sources.cmake" OPTIONAL)     # exact 80-bit arithmetic for the x87 unit, if it is brought: compiled into the run time
if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_x64 PROPERTIES EXPORT_NAME legacy_x64)
    install(TARGETS nue_legacy_x64 EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

# How recompiled code is compiled: contraction would change results, and its memory has no C++ types. cmpxchg16b, and on x86-64 what the console's processor has too.
function(nue_x64_generated_options target)
    target_compile_options(${target} PRIVATE -ffp-contract=off -fno-strict-aliasing)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|x64")
        target_compile_options(${target} PRIVATE -mcx16 -msse4.2 -mpopcnt)
    endif()
endfunction()

# ---- development tool
set(NUE_X64_HAS_TOOL OFF)
if(NUE_WITH_LEGACY_X64 AND NOT CMAKE_CROSSCOMPILING AND NOT ANDROID AND NOT IOS)
    if(MSVC AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "NUE_WITH_LEGACY_X64 needs clang (or gcc): so does the code that the recompiler writes")
    endif()
    set(NUE_X64_HAS_TOOL ON)
    file(GLOB NUE_X64_ZYDIS "${NUE_X64_DIR}/third_party/zydis/src/*.c" "${NUE_X64_DIR}/third_party/zycore/src/*.c")
    add_library(nue_x64_zydis STATIC ${NUE_X64_ZYDIS})       # zycore/src/API (threads, terminals) is not needed
    target_include_directories(nue_x64_zydis SYSTEM PUBLIC "${NUE_X64_DIR}/third_party/zydis/include" "${NUE_X64_DIR}/third_party/zycore/include"
                                             PRIVATE "${NUE_X64_DIR}/third_party/zydis/src")
    target_compile_definitions(nue_x64_zydis PUBLIC ZYDIS_STATIC_BUILD ZYCORE_STATIC_BUILD)
    target_compile_options(nue_x64_zydis PRIVATE -w)

    file(GLOB NUE_X64_TOOL CONFIGURE_DEPENDS "${NUE_X64_DIR}/image/*.cpp" "${NUE_X64_DIR}/analyse/*.cpp" "${NUE_X64_DIR}/recomp/*.cpp")
    list(FILTER NUE_X64_TOOL EXCLUDE REGEX "/recomp/main\\.cpp$")
    add_library(nue_x64_recomp_core STATIC ${NUE_X64_TOOL})  # the tool without its main: tests link it
    target_include_directories(nue_x64_recomp_core PUBLIC "${NUE_X64_DIR}" "${NUE_X64_ROOT}/include")
    target_include_directories(nue_x64_recomp_core SYSTEM PRIVATE "${NUE_X64_ROOT}/src/legacy/x360/third_party/tomlplusplus")
    target_compile_features(nue_x64_recomp_core PUBLIC cxx_std_20)
    target_compile_definitions(nue_x64_recomp_core PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    find_package(Threads REQUIRED)
    target_link_libraries(nue_x64_recomp_core PUBLIC nue_x64_zydis Threads::Threads)
    add_executable(nue_x64_recomp "${NUE_X64_DIR}/recomp/main.cpp")
    target_link_libraries(nue_x64_recomp PRIVATE nue_x64_recomp_core)

    # nue_x64_recompile(<variable> <name> <image> <folder> [CONFIG <toml>] [ARGUMENTS ...] [DEPENDS ...] [FILES <count>])
    # The C++ of an image, at build time. <variable> gets the sources. FILES: how many <name>_NNNN.cpp there are (1; an image with more than Config::chunk_bytes of code
    # has more).
    function(nue_x64_recompile variable name image folder)
        cmake_parse_arguments(PARSE_ARGV 4 _a "" "CONFIG;FILES" "ARGUMENTS;DEPENDS")
        if(NOT _a_FILES)
            set(_a_FILES 1)
        endif()
        set(_sources "${folder}/${name}_table.cpp")
        math(EXPR _last "${_a_FILES} - 1")
        foreach(_i RANGE ${_last})
            string(LENGTH "${_i}" _digits)
            string(SUBSTRING "0000${_i}" ${_digits} 4 _number)
            list(APPEND _sources "${folder}/${name}_${_number}.cpp")
        endforeach()
        set(_config)
        if(_a_CONFIG)
            set(_config --config "${_a_CONFIG}")
        endif()
        add_custom_command(OUTPUT ${_sources} "${folder}/${name}.h"
            COMMAND nue_x64_recomp "${image}" --name "${name}" --out "${folder}" ${_config} ${_a_ARGUMENTS}
            COMMAND ${CMAKE_COMMAND} -E touch ${_sources} "${folder}/${name}.h"      # it leaves files alone that did not change
            DEPENDS nue_x64_recomp "${image}" ${_a_CONFIG} ${_a_DEPENDS}
            COMMENT "x64: recompiling ${name}" VERBATIM)
        set_source_files_properties(${_sources} PROPERTIES COMPILE_OPTIONS "-w")
        set(${variable} ${_sources} PARENT_SCOPE)
    endfunction()
endif()
set(NUE_X64_HAS_TOOL ${NUE_X64_HAS_TOOL} PARENT_SCOPE)

if(NUE_BUILD_TESTS AND EXISTS "${NUE_X64_ROOT}/tests/legacy/x64/CMakeLists.txt")
    add_subdirectory("${NUE_X64_ROOT}/tests/legacy/x64" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
