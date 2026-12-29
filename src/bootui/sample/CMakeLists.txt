# nue_sample_bootui: the first-run windows on a real renderer (needs -DNUE_WITH_GFX=ON and the SDL3 backend for nue::entry).
add_executable(nue_sample_bootui main.cpp)
target_link_libraries(nue_sample_bootui PRIVATE nue::bootui nue::nue nue::entry nue_internal)

# CI smoke test: no window, no GPU, the null backend and bgfx's Noop renderer; it runs the whole loop (layout, GPU objects, draw calls, present, shutdown).
if(NUE_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME nue_bootui_smoke COMMAND nue_sample_bootui --noop --frames 90)
    set_tests_properties(nue_bootui_smoke PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "bootui: 90 frames, 3 kinds of window")
endif()
