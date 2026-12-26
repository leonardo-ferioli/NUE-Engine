# legacy_xone_xbox: the console's own classes (Windows.Xbox) of an Xbox One title. A module of its own over nue::legacy_xone. Added from the root CMakeLists.txt by
# -DNUE_WITH_LEGACY_XONE_XBOX=ON. See docs/LEGACY_XONE_XBOX.md. One folder per namespace of the console, each with its own list of classes (module.cpp calls them):
#   support/   what the classes share: identifiers that are not known, work that ends later
#   system/    User                    input/    Controller, Gamepad          storage/    ConnectedStorageSpace         include/nue_legacy/xone_xbox/xbox.hpp
get_filename_component(NUE_XONE_XBOX_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT TARGET nue_legacy_xone)
    message(FATAL_ERROR "NUE_WITH_LEGACY_XONE_XBOX needs NUE_WITH_LEGACY_XONE")
endif()
file(GLOB_RECURSE NUE_XONE_XBOX_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
add_library(nue_legacy_xone_xbox STATIC ${NUE_XONE_XBOX_SOURCES})
add_library(nue::legacy_xone_xbox ALIAS nue_legacy_xone_xbox)
target_include_directories(nue_legacy_xone_xbox PUBLIC "$<BUILD_INTERFACE:${NUE_XONE_XBOX_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${NUE_XONE_XBOX_ROOT}/src/legacy/xone")
target_link_libraries(nue_legacy_xone_xbox PUBLIC nue_legacy_xone)
set_target_properties(nue_legacy_xone_xbox PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_xone_xbox PROPERTIES EXPORT_NAME legacy_xone_xbox)
    install(TARGETS nue_legacy_xone_xbox EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_XONE_XBOX_ROOT}/tests/legacy/xone_xbox/CMakeLists.txt")
    add_subdirectory("${NUE_XONE_XBOX_ROOT}/tests/legacy/xone_xbox" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
