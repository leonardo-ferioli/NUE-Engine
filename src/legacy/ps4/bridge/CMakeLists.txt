# legacy_ps4_bridge: what stands between recompiled PlayStation 4 code and NUE. -DNUE_WITH_LEGACY_PS4_BRIDGE=ON, or any module that stands on it. See README.md.
#   imports/   the console's libraries as tables of host functions, bound by NID       include/nue_legacy/ps4/bridge/library.hpp, nid.hpp, abi.hpp
#   memory/    the window of address space a title lives in                            memory.hpp
#   threads/   guest threads, their control block and thread-local storage             thread.hpp
#   process/   images loaded, linked and started; the end of the title                 process.hpp
#   services/  what the console's modules ask of each other                            services.hpp, sound_decoder.hpp, errors.hpp, host_program.hpp
get_filename_component(NUE_PS4_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
file(GLOB_RECURSE NUE_PS4_BRIDGE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
add_library(nue_legacy_ps4_bridge STATIC ${NUE_PS4_BRIDGE_SOURCES})
add_library(nue::legacy_ps4_bridge ALIAS nue_legacy_ps4_bridge)
target_include_directories(nue_legacy_ps4_bridge PUBLIC "$<BUILD_INTERFACE:${NUE_PS4_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(nue_legacy_ps4_bridge PUBLIC nue_legacy_x64 nue_legacy_ps4_loader)
set_target_properties(nue_legacy_ps4_bridge PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_ps4_bridge PROPERTIES EXPORT_NAME legacy_ps4_bridge)
    install(TARGETS nue_legacy_ps4_bridge EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
if(NUE_BUILD_TESTS AND EXISTS "${NUE_PS4_ROOT}/tests/legacy/ps4/bridge")
    include("${NUE_PS4_ROOT}/tests/legacy/ps4/tests.cmake")
    nue_ps4_tests(bridge)
endif()
