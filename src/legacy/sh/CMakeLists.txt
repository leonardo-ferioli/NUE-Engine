# legacy_sh: what the consoles with a SuperH processor share (Saturn, Dreamcast). See README.md.
#   runtime/     the library nue_legacy_sh: what recompiled code and the consoles' modules need while a game runs      include/nue_legacy/sh/
#   isa/         the instruction table and its decoder: the tool, the interpreter and the assembler of the tests
#   config/ analyse/ emit/ main.cpp     the tool nue_sh_recomp: a guest program -> C++                                 (development machine only)
#   interp/      a module of its own, nue_legacy_sh_interp: the same instructions interpreted, the reference of the tests
if(TARGET nue_legacy_sh)
    return()
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../machine/cmake/NueToml.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueShGuest.cmake")
get_property(NUE_SH_REPOSITORY GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The SuperH consoles need a 64-bit host: guest memory is a reserved window (docs/GUEST_MEMORY.md)")
endif()

# ---- run time. Sources in third_party/ (the model of the SH-4's approximations) are compiled without warnings
file(GLOB NUE_SH_RUNTIME CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/runtime/*.cpp")
file(GLOB_RECURSE NUE_SH_OUTSIDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/third_party/*.cpp")
nue_legacy_headers_source("${CMAKE_CURRENT_BINARY_DIR}/sh_headers.cpp" sh sh/ops)
add_library(nue_legacy_sh STATIC ${NUE_SH_RUNTIME} ${NUE_SH_OUTSIDE} "${CMAKE_CURRENT_BINARY_DIR}/sh_headers.cpp")
add_library(nue::legacy_sh ALIAS nue_legacy_sh)
target_include_directories(nue_legacy_sh PUBLIC "$<BUILD_INTERFACE:${NUE_SH_REPOSITORY}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_sh PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_sh PUBLIC nue::nue nue_legacy_machine)
set_target_properties(nue_legacy_sh PROPERTIES POSITION_INDEPENDENT_CODE ON)
nue_legacy_compile_options(nue_legacy_sh)
if(NOT MSVC)
    target_compile_options(nue_legacy_sh PRIVATE -fno-strict-aliasing -ffp-contract=off)
    if(NUE_SH_OUTSIDE)
        set_source_files_properties(${NUE_SH_OUTSIDE} PROPERTIES COMPILE_OPTIONS "-w")
    endif()
endif()

# ---- the instruction table: small, used by the interpreter too, so it is built for every platform
file(GLOB NUE_SH_ISA CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/isa/*.cpp")
add_library(nue_sh_isa STATIC ${NUE_SH_ISA})
target_include_directories(nue_sh_isa PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(nue_sh_isa PUBLIC nue_legacy_sh)
set_target_properties(nue_sh_isa PROPERTIES POSITION_INDEPENDENT_CODE ON)
nue_legacy_compile_options(nue_sh_isa)

# ---- the tool
if(NOT ANDROID AND NOT IOS)
    nue_legacy_use_toml()
    file(GLOB NUE_SH_TOOL CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/config/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/analyse/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/emit/*.cpp")
    add_library(nue_sh_recomp_parts STATIC EXCLUDE_FROM_ALL ${NUE_SH_TOOL})
    target_include_directories(nue_sh_recomp_parts PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(nue_sh_recomp_parts PUBLIC nue_sh_isa PRIVATE nue_legacy_toml)
    nue_legacy_compile_options(nue_sh_recomp_parts)
    add_executable(nue_sh_recomp main.cpp)
    target_link_libraries(nue_sh_recomp PRIVATE nue_sh_recomp_parts)
    nue_legacy_compile_options(nue_sh_recomp)
endif()

if(NUE_BUILD_TESTS AND NOT ANDROID AND NOT IOS)
    add_subdirectory("${NUE_SH_REPOSITORY}/tests/legacy/sh" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
