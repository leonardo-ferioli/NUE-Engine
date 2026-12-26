# legacy_x86: 32-bit x86, as the Xbox runs it. README.md says what is where.
#   nue_legacy_x86      what recompiled code and a console's bridge use: headers in include/nue_legacy/x86, runtime/ (static library, nue::legacy_x86)
#   nue_x86_tools       the recompiler as a library, for the program and for tests (development machines only)
#   nue_x86_recomp      the program
#   nue_x86_assembler   the assembler of the tests: Zydis's encoder (header only, tests/legacy/x86/asm.hpp)
# Zydis and Zycore stand in the x86-64 family's folder, toml++ and fmt in the Xbox 360 module's: one copy of each in the tree (docs/THIRD_PARTY_X86.md). Only the files
# are used, not those modules.
set(NUE_X86_X64_TP "${NUE_X86_SOURCE_ROOT}/src/legacy/x64/third_party")
set(NUE_X86_X360_TP "${NUE_X86_SOURCE_ROOT}/src/legacy/x360/third_party")

file(GLOB runtime CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/*.cpp")
add_library(nue_legacy_x86 STATIC ${runtime})
add_library(nue::legacy_x86 ALIAS nue_legacy_x86)
nue_x86_options(nue_legacy_x86)
target_include_directories(nue_legacy_x86 PUBLIC "${NUE_X86_SOURCE_ROOT}/include")
target_include_directories(nue_legacy_x86 SYSTEM PUBLIC "${NUE_X86_X360_TP}/simde")
target_compile_features(nue_legacy_x86 PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_x86 PUBLIC nue::nue)
set_target_properties(nue_legacy_x86 PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NOT ANDROID AND NOT IOS)
    file(GLOB zydis "${NUE_X86_X64_TP}/zydis/src/*.c" "${NUE_X86_X64_TP}/zycore/src/*.c")     # zycore/src/API (threads, terminals) is not needed
    add_library(nue_x86_zydis STATIC ${zydis})
    target_include_directories(nue_x86_zydis SYSTEM PUBLIC "${NUE_X86_X64_TP}/zydis/include" "${NUE_X86_X64_TP}/zycore/include" PRIVATE "${NUE_X86_X64_TP}/zydis/src")
    target_compile_definitions(nue_x86_zydis PUBLIC ZYDIS_STATIC_BUILD ZYCORE_STATIC_BUILD)
    target_compile_options(nue_x86_zydis PRIVATE -w)
    add_library(nue_x86_assembler INTERFACE)
    target_link_libraries(nue_x86_assembler INTERFACE nue_x86_zydis)

    set(tools "")
    foreach(folder analyse recomp)
        file(GLOB found CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${folder}/*.cpp")
        list(APPEND tools ${found})
    endforeach()
    add_library(nue_x86_tools STATIC ${tools})
    nue_x86_options(nue_x86_tools)
    target_include_directories(nue_x86_tools PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(nue_x86_tools SYSTEM PUBLIC "${NUE_X86_X360_TP}/fmt/include" PRIVATE "${NUE_X86_X360_TP}/tomlplusplus")
    target_compile_definitions(nue_x86_tools PUBLIC FMT_HEADER_ONLY=1)
    target_link_libraries(nue_x86_tools PUBLIC nue_legacy_x86 nue_x86_zydis)
    add_executable(nue_x86_recomp tool/main.cpp)
    nue_x86_options(nue_x86_recomp)
    target_link_libraries(nue_x86_recomp PRIVATE nue_x86_tools)
endif()

if(NUE_BUILD_TESTS AND NUE_X86_TESTS AND NOT ANDROID AND NOT IOS)
    nue_x86_tests(x86 "${NUE_X86_SOURCE_ROOT}/tests/legacy/x86" nue_x86_tools)
endif()
