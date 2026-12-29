# NUE first-run windows: library nue_bootui (static; alias nue::bootui), its tests and its sample.
#   include/nue_bootui/bootui.h   public C API
#   src/bootui/layout.*           where everything goes in a frame, as a list of rectangles (no graphics module involved)
#   src/bootui/canvas.*, tables.* what a frame is drawn with: the dot matrix, the wordmark and the palette of the README figures
#   src/bootui/draw_bgfx.cpp      the rectangles through bgfx (only with -DNUE_WITH_GFX=ON; draw_none.cpp otherwise)
# The module only needs the public engine API (nue::nue). Root contract: the root CMakeLists calls add_subdirectory(src/bootui) after the
# engine library and the graphics module are defined.
cmake_minimum_required(VERSION 3.21)

get_filename_component(NUE_BOOTUI_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
option(NUE_BOOTUI_TESTS "Build tests/bootui" ${NUE_BUILD_TESTS})

set(_nue_bootui_draws OFF)
if(NUE_WITH_GFX AND TARGET bgfx)
    set(_nue_bootui_draws ON)
endif()

set(NUE_BOOTUI_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/bootui.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/canvas.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/errors.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/layout.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/tables.cpp")
if(_nue_bootui_draws)
    list(APPEND NUE_BOOTUI_SOURCES "${CMAKE_CURRENT_LIST_DIR}/draw_bgfx.cpp")
else()
    list(APPEND NUE_BOOTUI_SOURCES "${CMAKE_CURRENT_LIST_DIR}/draw_none.cpp")
endif()

add_library(nue_bootui STATIC ${NUE_BOOTUI_SOURCES})
add_library(nue::bootui ALIAS nue_bootui)
target_include_directories(nue_bootui PUBLIC "$<BUILD_INTERFACE:${NUE_BOOTUI_ROOT}/include>")
target_include_directories(nue_bootui PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(nue_bootui PUBLIC cxx_std_17)
target_link_libraries(nue_bootui PUBLIC nue::nue)
set_target_properties(nue_bootui PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(_nue_bootui_draws)
    set_target_properties(nue_bootui PROPERTIES CXX_STANDARD 20)      # bx/platform.h of the bgfx headers requires C++20
    target_include_directories(nue_bootui PRIVATE
        "$<TARGET_PROPERTY:bgfx,INTERFACE_INCLUDE_DIRECTORIES>"
        "$<TARGET_PROPERTY:bx,INTERFACE_INCLUDE_DIRECTORIES>"
        "${NUE_BGFX_CMAKE_DIR}/bgfx/examples")      # common/imgui/*.bin.h: bgfx's pre-compiled shaders for every renderer (THIRD_PARTY_GFX.md)
    if(MSVC)
        target_compile_definitions(nue_bootui PRIVATE __STDC_LIMIT_MACROS __STDC_FORMAT_MACROS __STDC_CONSTANT_MACROS)
    endif()
    # The bgfx libraries are linked into nue; this module uses the bgfx API directly, so whoever links it links them too.
    target_link_libraries(nue_bootui PRIVATE bgfx bx bimg)
endif()

# Test executables become app bundles under the Xcode generator of iOS, as the asset module's: the library alone is built there.
if(NUE_BOOTUI_TESTS AND NOT NUE_OS STREQUAL "ios" AND EXISTS "${NUE_BOOTUI_ROOT}/tests/bootui/CMakeLists.txt")
    add_subdirectory("${NUE_BOOTUI_ROOT}/tests/bootui" "${CMAKE_CURRENT_BINARY_DIR}/tests_bootui")
endif()

# The sample opens a window when it is run by hand; the tests only run it with no window and bgfx's Noop renderer.
if(_nue_bootui_draws AND NUE_BUILD_SAMPLES AND NUE_HAVE_SDL3 AND NOT NUE_OS STREQUAL "ios" AND NOT NUE_OS STREQUAL "android")
    add_subdirectory(sample)
endif()
