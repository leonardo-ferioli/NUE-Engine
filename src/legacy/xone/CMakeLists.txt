# legacy_xone: the Xbox One system for a title recompiled from x86-64 to C++ (Level A: plain C++, no x86 code is ever run). Added from the root CMakeLists.txt by
# -DNUE_WITH_LEGACY_XONE=ON. See docs/LEGACY_XONE.md.
#   bridge/   guest addresses, calling convention                          include/nue_legacy/xone/bridge.hpp, com.hpp
#   loader/   PE images, modules, start of the title                       include/nue_legacy/xone/loader.hpp
#   system/   configuration, tables of libraries                           include/nue_legacy/xone/system.hpp, library.hpp
#   kernel/   kernelx: threads, fibers, synchronisation, memory, files, completion ports, time, text
#   com/      combase: strings, contexts, streams; bcrypt, etwplus        include/nue_legacy/xone/combase.hpp
#   crt/      msvcr110: the C runtime                                    include/nue_legacy/xone/exceptions.hpp
#   cxx/      types and exceptions that the C++ runtimes throw
#   stl/      msvcp110: streams, locale, concurrent queue
#   winrt/    vccorlib110 (C++/CX), activation, events, async            include/nue_legacy/xone/winrt.hpp, winrt_events.hpp, winrt_async.hpp
#   winrt/app/  the application: CoreApplication, window, package         include/nue_legacy/xone/app_model.hpp
get_filename_component(NUE_XONE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "NUE_WITH_LEGACY_XONE needs a 64-bit host: guest pointers are host pointers")
endif()

file(GLOB_RECURSE NUE_XONE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
list(FILTER NUE_XONE_SOURCES EXCLUDE REGEX "/tools/")
add_library(nue_legacy_xone STATIC ${NUE_XONE_SOURCES})
add_library(nue::legacy_xone ALIAS nue_legacy_xone)
target_include_directories(nue_legacy_xone PUBLIC "$<BUILD_INTERFACE:${NUE_XONE_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_legacy_xone PUBLIC cxx_std_20)
target_link_libraries(nue_legacy_xone PUBLIC nue::nue)
if(WIN32)
    target_link_libraries(nue_legacy_xone PRIVATE synchronization)
endif()
set_target_properties(nue_legacy_xone PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(nue_xone_imports "${CMAKE_CURRENT_LIST_DIR}/tools/imports.cpp")       # what a program imports and the layer has
    target_link_libraries(nue_xone_imports PRIVATE nue_legacy_xone)
endif()

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_xone PROPERTIES EXPORT_NAME legacy_xone)
    install(TARGETS nue_legacy_xone EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_XONE_ROOT}/tests/legacy/xone/CMakeLists.txt")
    add_subdirectory("${NUE_XONE_ROOT}/tests/legacy/xone" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
