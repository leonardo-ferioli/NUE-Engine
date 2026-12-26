// Runs the same Level A calls on two renderers and compares what they leave behind.
#pragma once
#include "common.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include <cmath>
#include <functional>
#include <map>

namespace d3d11x_test {

struct Image { std::string name; Format format = Format::Unknown; uint32_t width = 0, height = 0; std::vector<std::byte> bytes; };
using Images = std::vector<Image>;

inline Image read_texture(Device& d, ResourceId r, const char* name, uint32_t subresource = 0) {
    ResourceDesc s = *d.describe(r);
    const SubresourceLayout l = subresource_layout(s, subresource);
    s.usage = Usage::Staging; s.bind = 0; s.misc = 0; s.width = l.width; s.height = l.height; s.layers = s.mips = 1; s.cpu_access = 0x20000;
    const ResourceId staging = d.create_resource(s);
    Context& c = d.immediate();
    c.copy_region(staging, 0, 0, 0, 0, r, subresource, nullptr);
    const Mapped m = c.map(staging, 0, MapType::Read);
    Image i{name, s.format, l.width, l.rows, std::vector<std::byte>(size_t(l.row_pitch) * l.rows)};
    for (uint32_t y = 0; y < l.rows && !m.bytes.empty(); ++y) std::memcpy(i.bytes.data() + size_t(y) * l.row_pitch, m.bytes.data() + size_t(y) * m.row_pitch, l.row_pitch);
    if (m.bytes.empty()) i.bytes.clear();   // the device was lost: compare() says no
    c.unmap(staging, 0);
    d.destroy(staging);
    return i;
}
inline Image read_buffer(Device& d, ResourceId r, const char* name) {
    ResourceDesc s;
    s.width = d.describe(r)->width; s.usage = Usage::Staging; s.cpu_access = 0x20000;
    const ResourceId staging = d.create_resource(s);
    Context& c = d.immediate();
    c.copy_resource(staging, r);
    const Mapped m = c.map(staging, 0, MapType::Read);
    CHECK_EQ(m.bytes.size(), size_t(s.width));
    Image i{name, Format::R32_UINT, s.width / 4, 1, std::vector<std::byte>(m.bytes.begin(), m.bytes.end())};
    c.unmap(staging, 0);
    d.destroy(staging);
    return i;
}

inline float half(uint16_t h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 31 ? (m ? NAN : INFINITY) : e ? std::ldexp(float(m + 1024), e - 25) : std::ldexp(float(m), -24);
    return h & 0x8000 ? -v : v;
}
struct Difference { size_t values = 0, different = 0; double worst = 0; };
// tolerance: in steps of 1/255 for 8-bit formats, relative (with a floor of 1) for floats, exact for integers.
inline Difference compare(const Image& a, const Image& b, double tolerance) {
    Difference d;
    const auto value = [&](double x, double y, double scale) {
        ++d.values;
        if (x == y || (std::isnan(x) && std::isnan(y))) return;
        const double e = std::isfinite(x) && std::isfinite(y) ? std::fabs(x - y) * scale : 1e9;
        d.worst = std::max(d.worst, e);
        d.different += e > tolerance;
    };
    if (a.bytes.empty() || a.bytes.size() != b.bytes.size()) return {1, 1, 1e9};
    const uint32_t f = uint32_t(a.format);
    if (f == uint32_t(Format::R32G32B32A32_FLOAT) || f == uint32_t(Format::R32_FLOAT) || f == uint32_t(Format::D32_FLOAT) || f == uint32_t(Format::R32_TYPELESS)) {
        for (size_t i = 0; i + 4 <= a.bytes.size(); i += 4) {
            float x, y;
            std::memcpy(&x, &a.bytes[i], 4); std::memcpy(&y, &b.bytes[i], 4);
            value(x, y, 255.0 / std::max(1.0, double(std::fabs(x))));
        }
    } else if (f == uint32_t(Format::R16G16B16A16_FLOAT)) {
        for (size_t i = 0; i + 2 <= a.bytes.size(); i += 2) { uint16_t x, y; std::memcpy(&x, &a.bytes[i], 2); std::memcpy(&y, &b.bytes[i], 2); value(half(x), half(y), 255.0 / std::max(1.0, double(std::fabs(half(x))))); }
    } else if (f == uint32_t(Format::R32_UINT) || f == 3 /* R32G32B32A32_UINT */) {
        for (size_t i = 0; i + 4 <= a.bytes.size(); i += 4) { uint32_t x, y; std::memcpy(&x, &a.bytes[i], 4); std::memcpy(&y, &b.bytes[i], 4); value(x, y, 1e6); }
    } else {
        for (size_t i = 0; i < a.bytes.size(); ++i) value(double(a.bytes[i]), double(b.bytes[i]), 1);
    }
    return d;
}

struct Drawing {
    const char* name;
    std::function<Images(Device&)> run;
    double tolerance = 2, allowed = 0.002;                              // allowed: part of the values, for edges
    std::function<Images(Device&, PlacedGpu&)> placed = nullptr;        // in place of run: with resources in memory of the caller
    Images operator()(Gpu& gpu, const std::function<void(const std::string&)>& log) const {
        PlacedGpu p(gpu, log);
        Device d(placed ? static_cast<Gpu&>(p) : gpu, {log});
        return placed ? placed(d, p) : run(d);
    }
};
std::vector<Drawing> drawings();
}  // namespace d3d11x_test
