# legacy_xone_audio: the sound of an Xbox One title. A module of its own over nue::legacy_xone, added from the root CMakeLists.txt by -DNUE_WITH_LEGACY_XONE_AUDIO=ON.
# See docs/LEGACY_XONE_AUDIO.md.
#   output/    where the sound goes: a stream of nue_audio, or a clock when there is no device
#   wasapi/    mmdevapi.dll and the objects a title gets from it           include/nue_legacy/xone_audio/audio.hpp
#   apu/       memory that the console's audio processor sees
#   acp/       acphal.dll: the audio processor itself
#   media/     mfplat.dll and mfreadwrite.dll
get_filename_component(NUE_XONE_AUDIO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT TARGET nue_legacy_xone)
    message(FATAL_ERROR "NUE_WITH_LEGACY_XONE_AUDIO needs NUE_WITH_LEGACY_XONE")
endif()
file(GLOB_RECURSE NUE_XONE_AUDIO_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
add_library(nue_legacy_xone_audio STATIC ${NUE_XONE_AUDIO_SOURCES})
add_library(nue::legacy_xone_audio ALIAS nue_legacy_xone_audio)
target_include_directories(nue_legacy_xone_audio PUBLIC "$<BUILD_INTERFACE:${NUE_XONE_AUDIO_ROOT}/include>" PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${NUE_XONE_AUDIO_ROOT}/src/legacy/xone")
target_link_libraries(nue_legacy_xone_audio PUBLIC nue_legacy_xone)
# The XMA decoder of the audio processor is the Xbox 360 module's unit: its library when that module is built, else its one source file, which needs only nue_audio.
if(TARGET nue_legacy_x360_xma)
    target_link_libraries(nue_legacy_xone_audio PRIVATE nue_legacy_x360_xma)
else()
    target_sources(nue_legacy_xone_audio PRIVATE "${NUE_XONE_AUDIO_ROOT}/src/legacy/x360/audio/xma_unit.cpp")
    target_link_libraries(nue_legacy_xone_audio PRIVATE nue::audio)
    target_include_directories(nue_legacy_xone_audio PRIVATE "${NUE_XONE_AUDIO_ROOT}/src/legacy/x360/include")
endif()
set_target_properties(nue_legacy_xone_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NUE_INSTALL)
    include(GNUInstallDirs)
    set_target_properties(nue_legacy_xone_audio PROPERTIES EXPORT_NAME legacy_xone_audio)
    install(TARGETS nue_legacy_xone_audio EXPORT nueTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()

if(NUE_BUILD_TESTS AND EXISTS "${NUE_XONE_AUDIO_ROOT}/tests/legacy/xone_audio/CMakeLists.txt")
    add_subdirectory("${NUE_XONE_AUDIO_ROOT}/tests/legacy/xone_audio" "${CMAKE_CURRENT_BINARY_DIR}/tests")
endif()
