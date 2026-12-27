# legacy_sm83: what the Game Boy and the Game Boy Color share. See README.md.
#   runtime/     the library nue_legacy_sm83: the run loop, the interpreter, traces and the comparison                   include/nue_legacy/sm83/
#   isa/         the instruction set for the tool, traces, the comparison and the assembler of the tests: a program that uses none of these does not get it
#   config/ analyse/ emit/ main.cpp     the tool nue_sm83_recomp: a cartridge -> C++                                    (development machine only)
if(TARGET nue_legacy_sm83)
    return()
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../machine/cmake/NueToml.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/NueSm83Guest.cmake")
get_property(NUE_SM83_REPOSITORY GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)

file(GLOB NUE_SM83_ISA CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/isa/*.cpp")
add_library(nue_sm83_isa STATIC EXCLUDE_FROM_ALL ${NUE_SM83_ISA})
target_include_directories(nue_sm83_isa PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_sm83_isa PUBLIC cxx_std_20)
set_target_properties(nue_sm83_isa PROPERTIES POSITION_INDEPENDENT_CODE ON)
nue_legacy_compile_options(nue_sm83_isa)

# ---- run time
file(GLOB NUE_SM83_RUNTIME CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/runtime/*.cpp")
nue_legacy_headers_source("${CMAKE_CURRENT_BINARY_DIR}/sm83_headers.cpp" sm83)
add_library(nue_legacy_sm83 STATIC ${NUE_SM83_RUNTIME} "${CMAKE_CURRENT_BINARY_DIR}/sm83_headers.cpp")
add_library(nue::legacy_sm83 ALIAS nue_legacy_sm83)
target_include_directories(nue_legacy_sm83 PUBLIC "$<BUILD_INTERFACE:${NUE_SM83_REPOSITORY}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_sm83 PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_sm83 PUBLIC nue::nue PRIVATE nue_sm83_isa)
set_target_properties(nue_legacy_sm83 PROPERTIES POSITION_INDEPENDENT_CODE ON)
nue_legacy_compile_options(nue_legacy_sm83)

# ---- the tool
if(NOT ANDROID AND NOT IOS)
    nue_legacy_use_toml()
    file(GLOB NUE_SM83_TOOL CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/config/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/analyse/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/emit/*.cpp")
    add_library(nue_sm83_recomp_parts STATIC EXCLUDE_FROM_ALL ${NUE_SM83_TOOL})
    target_include_directories(nue_sm83_recomp_parts PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(nue_sm83_recomp_parts PUBLIC nue_legacy_sm83 nue_sm83_isa PRIVATE nue_legacy_toml)
    nue_legacy_compile_options(nue_sm83_recomp_parts)
    add_executable(nue_sm83_recomp main.cpp)
    target_link_libraries(nue_sm83_recomp PRIVATE nue_sm83_recomp_parts)
    nue_legacy_compile_options(nue_sm83_recomp)
endif()

if(NUE_BUILD_TESTS AND NOT ANDROID AND NOT IOS)
    add_subdirectory("${NUE_SM83_REPOSITORY}/tests/legacy/sm83" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
