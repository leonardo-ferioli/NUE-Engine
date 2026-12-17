# Upscale module tests (owner: the upscale session). Added from src/upscale/CMakeLists.txt, the way src/assets adds tests/assets.
#   test_<name>.cpp      console only (NOOP gfx, no GPU): ctest nue_upscale_test_<name>; built with and without -DNUE_WITH_GFX=ON
#   gpu/test_<name>.cpp  real renderers WITHOUT a window (NUE_GFX_OFFSCREEN; nothing is shown, no sound): ctest nue_upscale_gpu_<name>; only with -DNUE_WITH_GFX=ON.
#                        A renderer that cannot start (no GPU, CI runner) is reported and skipped.
# The targets link nue::nue, which the root CMakeLists.txt defines after src/upscale: link items are resolved at generate time.

file(GLOB NUE_UPSCALE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/test_*.cpp")
foreach(src IN LISTS NUE_UPSCALE_TEST_SOURCES)
    get_filename_component(name "${src}" NAME_WE)
    string(REGEX REPLACE "^test_" "" short "${name}")
    set(target nue_upscale_test_${short})
    add_executable(${target} "${src}")
    target_link_libraries(${target} PRIVATE nue::nue nue_internal)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/src/upscale")
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES TIMEOUT 60 ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endforeach()

if(NUE_WITH_GFX)
    file(GLOB NUE_UPSCALE_GPU_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/gpu/test_*.cpp")
    foreach(src IN LISTS NUE_UPSCALE_GPU_SOURCES)
        get_filename_component(name "${src}" NAME_WE)
        string(REGEX REPLACE "^test_" "" short "${name}")
        set(target nue_upscale_gpu_${short})
        add_executable(${target} "${src}")
        set_target_properties(${target} PROPERTIES CXX_STANDARD 20)     # bx headers need C++20
        target_link_libraries(${target} PRIVATE nue::nue nue_internal bgfx bx bimg)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/src/upscale")
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES TIMEOUT 300 ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
        if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${NUE_UPSCALE_XESS_DLL}")   # XeSS looks for libxess.dll next to the executable
            add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${NUE_UPSCALE_XESS_DLL}" "$<TARGET_FILE_DIR:${target}>")
        endif()
    endforeach()
endif()
