# legacy_x360: Xbox 360 games on NUE. First piece: the static recompiler (XEX, PowerPC -> C++) and what its output needs to run on NUE's guest arena.
# Added from the root CMakeLists.txt by -DNUE_WITH_LEGACY_X360=ON. See docs/LEGACY_X360.md; origin and licences: docs/THIRD_PARTY_X360.md.
#   nue_x360_recomp    command line tool: executable + TOML config -> C++            (development machine only)
#   nue_x360_analyse   command line tool: jump tables of an executable -> TOML       (development machine only)
#   nue_legacy_x360    headers the generated C++ and its host include (interface library, nue::legacy_x360)
#   nue_legacy_x360_xma   the console's XMA audio unit for the host of a recompiled game (static library, nue::legacy_x360_xma, on nue::audio)
# The tools contain the PowerPC disassembler of GNU binutils (GPL-2.0-or-later), so they are separate programs. Nothing here is linked into libnue
# or into a game: a game links nue_legacy_x360, which carries no GPL code.
set(NUE_X360_ROOT "${CMAKE_CURRENT_LIST_DIR}")
set(NUE_X360_TP "${NUE_X360_ROOT}/third_party")

# ---- runtime side
add_library(nue_legacy_x360 INTERFACE)
add_library(nue::legacy_x360 ALIAS nue_legacy_x360)
target_include_directories(nue_legacy_x360 INTERFACE "${NUE_X360_ROOT}/include")
target_include_directories(nue_legacy_x360 SYSTEM INTERFACE "${NUE_X360_TP}/simde")
target_link_libraries(nue_legacy_x360 INTERFACE nue::nue)
target_compile_features(nue_legacy_x360 INTERFACE cxx_std_20)

# The console's XMA unit on nue::audio: every platform a game runs on.
add_library(nue_legacy_x360_xma STATIC audio/xma_unit.cpp)
add_library(nue::legacy_x360_xma ALIAS nue_legacy_x360_xma)
target_link_libraries(nue_legacy_x360_xma PUBLIC nue_legacy_x360 PRIVATE nue::audio)
set_target_properties(nue_legacy_x360_xma PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NUE_BUILD_TESTS AND NOT ANDROID AND NOT IOS)
    add_subdirectory("${NUE_X360_ROOT}/../../../tests/legacy/x360" "${CMAKE_CURRENT_BINARY_DIR}/tests_xma")
endif()

# ---- development tools: 64-bit desktop hosts, clang (the generated code needs clang as well)
if(ANDROID OR IOS OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    return()
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "NUE_WITH_LEGACY_X360 needs clang (found ${CMAKE_CXX_COMPILER_ID})")
endif()

add_library(nue_x360_loader STATIC
    disasm/ppc-dis.c disasm/disasm.c
    loader/disasm.cpp loader/xex.cpp loader/image.cpp loader/xdbf_wrapper.cpp loader/xex_patcher.cpp loader/memory_mapped_file.cpp
    analyse/function.cpp analyse/switch_tables.cpp
    third_party/lzx/lzxd.c third_party/aes/aes.c third_party/xxhash/xxhash.c)
target_include_directories(nue_x360_loader PUBLIC disasm loader analyse)
target_include_directories(nue_x360_loader SYSTEM PUBLIC third_party/fmt/include third_party/tomlplusplus third_party/xxhash third_party/simde
                                                  PRIVATE third_party/lzx third_party/aes third_party/sha1)
target_compile_features(nue_x360_loader PUBLIC cxx_std_20)
target_compile_definitions(nue_x360_loader PUBLIC FMT_HEADER_ONLY=1 _CRT_SECURE_NO_WARNINGS NOMINMAX)
target_compile_options(nue_x360_loader PRIVATE -w)   # imported code: its warnings are not ours to read on every build

set(NUE_X360_EMITTER recomp/recompiler.cpp recomp/recompiler_config.cpp recomp/nonvolatile_context.cpp recomp/volatile_locals.cpp recomp/unaligned_vectors.cpp recomp/whole_registers.cpp)
add_executable(nue_x360_recomp recomp/main.cpp recomp/test_recompiler.cpp ${NUE_X360_EMITTER})
add_executable(nue_x360_analyse analyse/main.cpp)
target_link_libraries(nue_x360_analyse PRIVATE nue_x360_loader)
target_compile_options(nue_x360_analyse PRIVATE -w)

# Xenia's PowerPC instruction tests need a Xenia checkout: tests/instructions/run.py builds and uses this target (not part of `all`).
add_executable(nue_x360_instruction_driver EXCLUDE_FROM_ALL
    tests/instructions/driver.cpp tests/instructions/assembler.cpp tests/instructions/ppc_tables.c ${NUE_X360_EMITTER})
target_include_directories(nue_x360_instruction_driver PRIVATE recomp tests/instructions)
set_source_files_properties(tests/instructions/ppc_tables.c PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

foreach(_t nue_x360_recomp nue_x360_instruction_driver)
    target_link_libraries(${_t} PRIVATE nue_x360_loader)
    target_precompile_headers(${_t} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${NUE_X360_ROOT}/recomp/pch.h>")
    target_compile_options(${_t} PRIVATE -w)
    if(NOT APPLE)
        target_compile_definitions(${_t} PRIVATE NUE_X360_RECOMP_USE_ALIAS)   # weak alias hooks: not available in Mach-O
    endif()
endforeach()

if(NUE_BUILD_TESTS)
    add_subdirectory(tests/pipeline)
endif()
