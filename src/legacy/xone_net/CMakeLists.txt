# legacy_xone_net: the network of an Xbox One title (ws2_32.dll). A module of its own over nue::legacy_xone: a title that never opens a socket does not link it. Added from
# the root CMakeLists.txt by -DNUE_WITH_LEGACY_XONE_NET=ON. See docs/LEGACY_XONE_NET.md.
#   host/      this machine's sockets, options and resolver; the only folder with system headers
#   address/   addresses in the guest's layout, their text, how far each is
#   socket/    a guest's socket: waiting, overlapped operations, events; the thread that watches them
#   winsock/   the functions of the library                               include/nue_legacy/xone_net/network.hpp
get_filename_component(NUE_XONE_NET_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT TARGET nue_legacy_xone)
    message(FATAL_ERROR "NUE_WITH_LEGACY_XONE_NET needs NUE_WITH_LEGACY_XONE")
endif()
file(GLOB_RECURSE NUE_XONE_NET_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
add_library(nue_legacy_xone_net STATIC ${NUE_XONE_NET_SOURCES})
add_library(nue::legacy_xone_net ALIAS nue_legacy_xone_net)
target_include_directories(nue_legacy_xone_net PUBLIC "$<BUILD_INTERFACE:${NUE_XONE_NET_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${NUE_XONE_NET_ROOT}/src/legacy/xone")
target_link_libraries(nue_legacy_xone_net PUBLIC nue_legacy_xone)
if(WIN32)
    target_link_libraries(nue_legacy_xone_net PRIVATE ws2_32)
endif()
set_target_properties(nue_legacy_xone_net PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_xone_net PROPERTIES EXPORT_NAME legacy_xone_net)
    install(TARGETS nue_legacy_xone_net EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_XONE_NET_ROOT}/tests/legacy/xone_net/CMakeLists.txt")
    add_subdirectory("${NUE_XONE_NET_ROOT}/tests/legacy/xone_net" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
