// For the tests that look at pixels: every renderer of bgfx that starts on this machine, and the CPU device beside it, whose pictures are the expected ones (tests/legacy/raster checks those against the
// definitions). Where no renderer starts, the test reports itself as skipped. NUE_RASTER_RENDERER=vulkan in the environment tries only that one.
#pragma once

#include "nue_legacy/raster/bgfx/device.hpp"
#include "nue_legacy/raster/software.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace raster_test {

using namespace nue::legacy::raster;

// OpenGL asks for a display even when nothing is shown. Without one, Mesa has a place of its own to draw in.
inline void without_a_display() {
#if defined(__linux__) && !defined(__ANDROID__)
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) setenv("EGL_PLATFORM", "surfaceless", 0);
#endif
}
inline bool wanted(const char* renderer) {
    const char* only = std::getenv("NUE_RASTER_RENDERER");
    return !only || !*only || std::strcmp(only, renderer) == 0;
}

// Calls try_on(graphics, software, name) for each. How many there were.
template <class F> int on_every_renderer(BgfxOptions options, F&& try_on) {
    without_a_display();
    int found = 0;
    for (const char* name : {"vulkan", "d3d12", "d3d11", "metal", "opengl"}) {
        if (!wanted(name)) continue;
        options.renderer = name;
        const std::unique_ptr<Device> graphics = create_bgfx_device(options);
        if (!graphics) {
            std::printf("  %s: not on this machine\n", name);
            continue;
        }
        std::printf("  %s: %s\n", name, graphics->caps().name);
        const std::unique_ptr<Device> software = create_software_device();
        try_on(*graphics, *software, name);
        ++found;
    }
    return found;
}

// How far apart two pictures are, in steps of the format: of each channel of a pixel. In halves a step is 1/1024 of the larger number, or 2^-14 below 1/16.
inline double half_number(uint16_t bits) {
    const int exponent = bits >> 10 & 31, part = bits & 0x3FF;
    const double size = exponent == 31 ? (part ? NAN : INFINITY) : exponent ? std::ldexp(1024 + part, exponent - 25) : std::ldexp(part, -24);
    return (bits & 0x8000) ? -size : size;
}
inline double steps_apart(Format f, const uint8_t* a, const uint8_t* b) {
    double most = 0;
    auto word = [](const uint8_t* p, size_t n) { return unsigned(p[n * 2] | p[n * 2 + 1] << 8); };
    auto far_apart = [&](double x, double y) { most = std::max(most, std::fabs(x - y)); };
    switch (f) {
        case Format::rgba8: for (int n = 0; n < 4; ++n) far_apart(a[n], b[n]); break;
        case Format::r8: far_apart(*a, *b); break;
        case Format::r16: far_apart(word(a, 0), word(b, 0)); break;
        case Format::rgb5a1: for (int shift : {0, 5, 10}) far_apart(word(a, 0) >> shift & 31, word(b, 0) >> shift & 31); if ((word(a, 0) ^ word(b, 0)) & 0x8000) most = 32; break;
        case Format::rgba16f:
            for (int n = 0; n < 4; ++n) {
                const double x = half_number(uint16_t(word(a, size_t(n)))), y = half_number(uint16_t(word(b, size_t(n)))), one = std::max(std::max(std::fabs(x), std::fabs(y)) / 1024, 1.0 / 16384);
                if (word(a, size_t(n)) != word(b, size_t(n))) most = std::max(most, std::isfinite(x) && std::isfinite(y) ? std::fabs(x - y) / one : 1e9);
            }
            break;
        case Format::depth: far_apart(double(a[0] | a[1] << 8 | a[2] << 16), double(b[0] | b[1] << 8 | b[2] << 16)); if (a[3] != b[3]) most = 1e9; break;
        case Format::count: break;
    }
    return most;
}

// Whether two pictures are the same but for `steps`, and `free` pixels that may be anything. When they are not: how many pixels differ, and where the first one is.
inline bool alike(const char* what, Format f, uint32_t width, const std::vector<uint8_t>& graphics, const std::vector<uint8_t>& software, double steps, size_t free = 0) {
    if (graphics.size() != software.size() || software.empty()) {
        std::printf("  %s: %u bytes, and %u expected\n", what, unsigned(graphics.size()), unsigned(software.size()));
        return false;
    }
    const size_t each = bytes_per_pixel(f);
    size_t wrong = 0, first = 0;
    double most = 0;
    for (size_t at = 0; at + each <= software.size(); at += each) {
        const double apart = steps_apart(f, &graphics[at], &software[at]);
        most = std::max(most, apart);
        if (apart > steps && wrong++ == 0) first = at;
    }
    if (wrong <= free) return true;
    std::printf("  %s: %u pixels of %u are more than %g steps apart, %g at most; the first is (%u, %u):", what, unsigned(wrong), unsigned(software.size() / each), steps, most, unsigned(first / each % width), unsigned(first / each / width));
    for (const std::vector<uint8_t>* picture : {&graphics, &software}) {
        for (size_t n = 0; n < each; ++n) std::printf(" %02X", (*picture)[first + n]);
        std::printf(picture == &graphics ? ", expected" : "\n");
    }
    return false;
}

inline std::vector<uint8_t> pixels_of(Device& device, Texture t, Format f, uint32_t width, uint32_t height, Rect area = {}) {
    if (area.width) width = uint32_t(area.width), height = uint32_t(area.height);
    const uint32_t pitch = width * bytes_per_pixel(f);
    std::vector<uint8_t> all(size_t(pitch) * height);
    if (!device.read_back(t, area, all.data(), pitch)) all.clear();
    return all;
}

// Numbers that are the same in every run.
struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return uint32_t(state >> 32);
    }
    uint32_t below(uint32_t end) { return next() % end; }
};

}  // namespace raster_test
