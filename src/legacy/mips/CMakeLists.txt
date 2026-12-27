# legacy_mips: what the consoles with a MIPS processor share (PlayStation, PlayStation 2, PSP, Nintendo 64). See README.md.
#   runtime/     the library nue_legacy_mips: what recompiled code and the consoles' modules need while a game runs   include/nue_legacy/mips/
#   decode/ config/ analyse/ emit/ main.cpp     the tool nue_mips_recomp: a guest program -> C++                       (development machine only)
#   interp/      a module of its own, nue_legacy_mips_interp: the same instructions interpreted, the reference of the tests
#   third_party/ rabbitizer (MIT), toml++ (MIT)     in the tool only. docs/THIRD_PARTY_MIPS.md
if(TARGET nue_legacy_mips)
    return()
endif()
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueLegacyModules.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueMipsGuest.cmake")
get_property(NUE_MIPS_REPOSITORY GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The MIPS consoles need a 64-bit host: guest memory is a reserved window (docs/GUEST_MEMORY.md)")
endif()

# ---- run time
file(GLOB NUE_MIPS_RUNTIME CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/runtime/*.cpp")
nue_legacy_headers_source("${CMAKE_CURRENT_BINARY_DIR}/mips_headers.cpp" mips mips/ops)
add_library(nue_legacy_mips STATIC ${NUE_MIPS_RUNTIME} "${CMAKE_CURRENT_BINARY_DIR}/mips_headers.cpp")
add_library(nue::legacy_mips ALIAS nue_legacy_mips)
target_include_directories(nue_legacy_mips PUBLIC "$<BUILD_INTERFACE:${NUE_MIPS_REPOSITORY}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_mips PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_mips PUBLIC nue::nue)
set_target_properties(nue_legacy_mips PROPERTIES POSITION_INDEPENDENT_CODE ON)
nue_legacy_compile_options(nue_legacy_mips)
if(NOT MSVC)
    target_compile_options(nue_legacy_mips PRIVATE -fno-strict-aliasing)
endif()

# toml++, for the tool and for loaders that read a project's description of a program (Nintendo 64)
add_library(nue_mips_toml INTERFACE)
target_include_directories(nue_mips_toml SYSTEM INTERFACE "${CMAKE_CURRENT_LIST_DIR}/third_party/tomlplusplus")

# ---- the tool
if(NOT ANDROID AND NOT IOS)
    file(GLOB_RECURSE NUE_RABBITIZER_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/third_party/rabbitizer/src/*.c")
    add_library(nue_mips_rabbitizer STATIC EXCLUDE_FROM_ALL ${NUE_RABBITIZER_SOURCES})
    target_include_directories(nue_mips_rabbitizer SYSTEM PUBLIC "${CMAKE_CURRENT_LIST_DIR}/third_party/rabbitizer/include" PRIVATE "${CMAKE_CURRENT_LIST_DIR}/third_party/rabbitizer/tables")
    set_target_properties(nue_mips_rabbitizer PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
    if(NOT MSVC)
        target_compile_options(nue_mips_rabbitizer PRIVATE -w)
    endif()

    file(GLOB NUE_MIPS_TOOL CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/decode/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/config/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/analyse/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/emit/*.cpp")
    add_library(nue_mips_recomp_parts STATIC EXCLUDE_FROM_ALL ${NUE_MIPS_TOOL})
    target_include_directories(nue_mips_recomp_parts PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(nue_mips_recomp_parts PUBLIC nue_legacy_mips nue_mips_rabbitizer PRIVATE nue_mips_toml)
    nue_legacy_compile_options(nue_mips_recomp_parts)
    add_executable(nue_mips_recomp main.cpp)
    target_link_libraries(nue_mips_recomp PRIVATE nue_mips_recomp_parts)
    nue_legacy_compile_options(nue_mips_recomp)
endif()

if(NUE_BUILD_TESTS AND NOT ANDROID AND NOT IOS)
    add_subdirectory("${NUE_MIPS_REPOSITORY}/tests/legacy/mips" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
