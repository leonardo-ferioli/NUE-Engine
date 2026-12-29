# legacy_cell_spu: the SPUs of the Cell. README.md says what is where.
#   nue_legacy_cell_spu    what recompiled SPU code and the console use: headers in include/nue_legacy/cell_spu, runtime/ (registry, run loop, ELF reader) and interp/
#   nue_spu_tools     the recompiler as a library: decode/, analyse/, recomp/ (development machines only)
#   nue_spu_recomp    the program, tool/main.cpp
# simde, xxHash, toml++ and fmt are the copies of src/legacy/x360/third_party (docs/THIRD_PARTY_CELL_SPU.md): only their folders are used, not that module.
set(NUE_SPU_TP "${NUE_PPC_SOURCE_ROOT}/src/legacy/x360/third_party")

file(GLOB runtime CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/interp/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/decode/*.cpp")
if(runtime)
    add_library(nue_legacy_cell_spu STATIC ${runtime})
    set(scope PUBLIC)
    nue_ppc_options(nue_legacy_cell_spu)
    target_include_directories(nue_legacy_cell_spu PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(nue_legacy_cell_spu SYSTEM PRIVATE "${NUE_SPU_TP}/xxhash")      # runtime/code_hash.cpp
    target_compile_definitions(nue_legacy_cell_spu PRIVATE _CRT_SECURE_NO_WARNINGS)            # getenv() in runtime/trace.cpp
    set_target_properties(nue_legacy_cell_spu PROPERTIES POSITION_INDEPENDENT_CODE ON)
else()
    add_library(nue_legacy_cell_spu INTERFACE)
    set(scope INTERFACE)
endif()
add_library(nue::legacy_cell_spu ALIAS nue_legacy_cell_spu)
target_include_directories(nue_legacy_cell_spu ${scope} "${NUE_PPC_SOURCE_ROOT}/include")
target_include_directories(nue_legacy_cell_spu SYSTEM ${scope} "${NUE_SPU_TP}/simde")
target_compile_features(nue_legacy_cell_spu ${scope} cxx_std_20)
target_link_libraries(nue_legacy_cell_spu ${scope} nue::nue)

if(NOT ANDROID AND NOT IOS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tool/main.cpp")
    file(GLOB tools CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/analyse/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/recomp/*.cpp")
    add_library(nue_spu_tools STATIC ${tools})
    nue_ppc_options(nue_spu_tools)
    target_include_directories(nue_spu_tools PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(nue_spu_tools SYSTEM PUBLIC "${NUE_SPU_TP}/fmt/include" PRIVATE "${NUE_SPU_TP}/tomlplusplus")
    target_compile_definitions(nue_spu_tools PUBLIC FMT_HEADER_ONLY=1 _CRT_SECURE_NO_WARNINGS NOMINMAX)
    target_link_libraries(nue_spu_tools PUBLIC nue_legacy_cell_spu)
    add_executable(nue_spu_recomp tool/main.cpp)
    nue_ppc_options(nue_spu_recomp)
    target_link_libraries(nue_spu_recomp PRIVATE nue_spu_tools)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/recompile.cmake" OPTIONAL)       # nue_spu_guest_test(), for the tests of this module and of the consoles

if(NUE_BUILD_TESTS AND NUE_PPC_TESTS AND NOT ANDROID AND NOT IOS)
    nue_ppc_tests(cell_spu "${NUE_PPC_SOURCE_ROOT}/tests/legacy/cell_spu")
endif()
