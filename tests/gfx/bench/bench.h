// What a build of the scene (scene.cpp, a DLL with its own bgfx inside) offers the harness (main.cpp).
#pragma once
#include <cstdint>

struct BenchFrame {
    double submit_ms;        // bgfx's render thread between the begin and the end of the frame's submission
    double render_mcycles;   // processor cycles of the render thread since the frame before, waiting not included
    double encode_ms;        // the calls that describe the frame (setUniform ... submit), on the calling thread
    double frame_ms;         // bgfx::frame without its waiting: too short to compare, not printed
};

#define BENCH_EXPORTS(X) \
    X(bool, bench_open, (const char* renderer)) \
    X(void, bench_frame, (BenchFrame* out)) \
    X(uint32_t, bench_picture, ())       /* a hash of what the frame looks like: the same for every build and, but for rounding, every renderer */ \
    X(void, bench_close, ())
