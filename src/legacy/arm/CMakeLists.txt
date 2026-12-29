# legacy_arm: the ARM family. README.md says what is where.
#   nue_legacy_arm_program   the description of a guest program that loaders write and the recompiler reads; stops and fibers
#   nue_legacy_arm_a32       what recompiled 32-bit code and the bridges of Game Boy Advance, Nintendo DS and Nintendo 3DS use
#   nue_legacy_arm_a64       the same for the 64-bit code of the Switch
#   nue_legacy_arm           all of them (nue::legacy_arm)
#   nue_arm_tools            the recompiler as a library, for the program and for tests (development machines only)
#   nue_arm_recomp           the program
# toml++ and fmt are the copies of src/legacy/x360/third_party (docs/THIRD_PARTY_ARM.md): only their folders are used, not that module.
set(NUE_ARM_X360_TP "${NUE_ARM_SOURCE_ROOT}/src/legacy/x360/third_party")

foreach(part common a32 a64)
    file(GLOB found CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/run/${part}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/run/${part}/*.c")
    set(run_${part} ${found})
endforeach()
nue_arm_library(nue_legacy_arm_program legacy_arm_program SOURCES ${run_common})
nue_arm_library(nue_legacy_arm_a32 legacy_arm_a32 SOURCES ${run_a32} LINK nue_legacy_arm_program)
file(GLOB a64_third_party CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/totk-pc-recomp/*.c")
nue_arm_library(nue_legacy_arm_a64 legacy_arm_a64 SOURCES ${run_a64} LINK nue_legacy_arm_program THIRD_PARTY ${a64_third_party} INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}")
# Recompiled code includes the header set for floating point and Advanced SIMD as "totk-pc-recomp/simd.h", through nue_legacy/arm/a64/simd.h.
target_include_directories(nue_legacy_arm_a64 SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
nue_arm_library(nue_legacy_arm legacy_arm LINK nue_legacy_arm_a32 nue_legacy_arm_a64)

if(NOT ANDROID AND NOT IOS)
    set(tools "")
    foreach(folder decode a32 a64 tool)
        file(GLOB_RECURSE found CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${folder}/*.cpp")
        list(APPEND tools ${found})
    endforeach()
    list(FILTER tools EXCLUDE REGEX "/tool/main\\.cpp$")
    add_library(nue_arm_tools STATIC ${tools})
    nue_arm_options(nue_arm_tools)
    target_include_directories(nue_arm_tools PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(nue_arm_tools SYSTEM PUBLIC "${NUE_ARM_X360_TP}/fmt/include" PRIVATE "${NUE_ARM_X360_TP}/tomlplusplus")
    target_compile_definitions(nue_arm_tools PUBLIC FMT_HEADER_ONLY=1)
    find_package(Threads REQUIRED)                                          # functions are rewritten and files written on every processor
    target_link_libraries(nue_arm_tools PUBLIC nue_legacy_arm_program Threads::Threads)
    add_executable(nue_arm_recomp tool/main.cpp)
    nue_arm_options(nue_arm_recomp)
    target_link_libraries(nue_arm_recomp PRIVATE nue_arm_tools)
endif()

if(NUE_BUILD_TESTS AND NUE_ARM_TESTS AND NOT ANDROID AND NOT IOS)
    nue_arm_headers(arm arm arm)
    nue_arm_tests(arm "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm" nue_arm_tools)
endif()
