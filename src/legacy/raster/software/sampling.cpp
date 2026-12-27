#include "sampling.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {

int64_t wrapped(int64_t i, int64_t count, Wrap wrap) {
    if (wrap == Wrap::clamp) return i < 0 ? 0 : i >= count ? count - 1 : i;
    const int64_t period = wrap == Wrap::mirror ? 2 * count : count;
    int64_t m = i % period;
    if (m < 0) m += period;
    return m < count ? m : period - 1 - m;
}

// The place along a row of `count` texels: exact, a double holds the product. NaN, and numbers so large that they no longer tell one texel from the next, are 0.
double place(float at, uint32_t count, Wrap wrap) {
    const double x = double(at) * count;
    if (wrap == Wrap::clamp) return x > 0 ? std::min(x, double(count)) : 0.0;
    return x > -1e15 && x < 1e15 ? x : 0.0;
}

Four mix(const Four& a, const Four& b, float share) {
    Four r;
    for (unsigned c = 0; c < 4; ++c) r[c] = a[c] + (b[c] - a[c]) * share;
    return r;
}

Four sample_one(const Surface& s, uint32_t level, Filter filter, const Sampler& sampler, float u, float v) {
    const Surface::Level& l = s.levels[level];
    const double x = place(u, l.width, sampler.u), y = place(v, l.height, sampler.v);
    auto texel = [&](int64_t column, int64_t row) { return s.load(level, uint32_t(wrapped(column, l.width, sampler.u)), uint32_t(wrapped(row, l.height, sampler.v))); };
    if (filter == Filter::point) return texel(int64_t(std::floor(x)), int64_t(std::floor(y)));
    const double left = std::floor(x - 0.5), top = std::floor(y - 0.5);          // the texels whose centres are around it
    const float right_share = float(x - 0.5 - left), lower_share = float(y - 0.5 - top);
    const int64_t column = int64_t(left), row = int64_t(top);
    return mix(mix(texel(column, row), texel(column + 1, row), right_share), mix(texel(column, row + 1), texel(column + 1, row + 1), right_share), lower_share);
}

}  // namespace

Four fetch(const Surface& s, const float* at) {
    const double level = std::nearbyint(double(at[2])), x = std::nearbyint(double(at[0])), y = std::nearbyint(double(at[1]));
    if (!(level >= 0 && level < double(s.levels.size()))) return {0, 0, 0, 0};
    const Surface::Level& l = s.levels[size_t(level)];
    if (!(x >= 0 && x < l.width && y >= 0 && y < l.height)) return {0, 0, 0, 0};
    return s.load(uint32_t(level), uint32_t(x), uint32_t(y));
}

Four sample(const Surface& s, const Sampler& sampler, float u, float v, float lod) {
    const Filter filter = lod > 0 ? sampler.min : sampler.mag;
    const uint32_t last = uint32_t(s.levels.size() - 1);
    if (!sampler.mips || last == 0 || !(lod > 0)) return sample_one(s, 0, filter, sampler, u, v);
    if (lod >= float(last)) return sample_one(s, last, filter, sampler, u, v);
    if (sampler.mip == Filter::point) return sample_one(s, uint32_t(std::ceil(lod + 0.5f) - 1.0f), filter, sampler, u, v);
    const uint32_t larger = uint32_t(lod);
    return mix(sample_one(s, larger, filter, sampler, u, v), sample_one(s, larger + 1, filter, sampler, u, v), lod - float(larger));
}

float level_of_detail(const Surface& s, const float* here, const float* right, const float* below) {
    const double width = s.desc.width, height = s.desc.height;
    const double xu = (double(right[0]) - here[0]) * width, xv = (double(right[1]) - here[1]) * height;
    const double yu = (double(below[0]) - here[0]) * width, yv = (double(below[1]) - here[1]) * height;
    const double x = xu * xu + xv * xv, y = yu * yu + yv * yv, longer = x > y ? x : y;
    if (!(longer > 0)) return -std::numeric_limits<float>::infinity();
    return float(0.5 * log2_of(longer));
}

bool needs_level_of_detail(const Surface& s, const Sampler& sampler) { return sampler.min != sampler.mag || (sampler.mips && s.levels.size() > 1); }

}  // namespace nue::legacy::raster::software
