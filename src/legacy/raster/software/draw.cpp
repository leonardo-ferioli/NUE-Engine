#include "draw.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {
Area area_of(const Rect& r) {                      // of a rectangle anywhere: the sum is made where it fits
    const int64_t right = std::min<int64_t>(int64_t(r.x) + r.width, INT32_MAX), bottom = std::min<int64_t>(int64_t(r.y) + r.height, INT32_MAX);
    return {r.x, r.y, int32_t(right), int32_t(bottom)};
}
}  // namespace

Draw::Draw(const DrawDesc& desc, const Decoded& program, const Surface* const* textures, const Attachments& to, Runner& runner)
    : desc_(desc), program_(program), to_(to), runner_(runner), output_(to.color, to.depth, desc.blend, desc.depth), view_(desc.viewport.x, desc.viewport.y, desc.viewport.width, desc.viewport.height),
      area_(Area{0, 0, int32_t(to.width), int32_t(to.height)}.within(area_of(desc.viewport))), early_(!program.discards && !program.writes_depth) {
    if (desc.scissor.width > 0 && desc.scissor.height > 0) area_ = area_.within(area_of(desc.scissor));
    for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n) if ((program.sampled >> n & 1) && textures[n] && needs_level_of_detail(*textures[n], desc.samplers[n])) blocks_ = true;
    if (!area_.empty()) runner_.start(program, desc, textures, blocks_ ? 4 : 1);
}

bool Draw::run() {
    if (area_.empty()) return true;
    const size_t count = desc_.indices.empty() ? desc_.vertices.size() : desc_.indices.size();
    const size_t each = desc_.topology == Topology::triangles ? 3 : desc_.topology == Topology::lines ? 2 : 1;
    bool fine = true;
    for (size_t n = 0; n + each <= count; n += each) {
        Corner corners[3];
        Read worst = Read::fine;
        for (size_t i = 0; i < each; ++i) worst = std::max(worst, corner(n + i, corners[i]));
        if (worst == Read::beyond) fine = false;
        if (worst != Read::fine) continue;
        if (each == 3) triangle(corners);
        else if (each == 2) line(corners[0], corners[1]);
        else point(corners[0]);
    }
    return fine;
}

Draw::Read Draw::corner(size_t n, Corner& c) const {
    const size_t index = desc_.indices.empty() ? n : desc_.indices[n];
    if (index >= desc_.vertices.size()) return Read::beyond;
    const Vertex& v = desc_.vertices[index];
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) || !std::isfinite(v.w)) return Read::unusable;
    c.x = v.x;
    c.y = v.y;
    c.z = v.z;
    c.w = v.w;
    const float given[8] = {v.s, v.t, v.q, v.fog, v.s1, v.t1, v.u, v.v};
    for (unsigned lane = 0; lane < 4; ++lane) {
        c.values[kColor0 * 4 + lane] = double(v.color0[lane]) / 255.0;
        c.values[kColor1 * 4 + lane] = double(v.color1[lane]) / 255.0;
        c.values[kTexcoord * 4 + lane] = given[lane];
        c.values[kExtra * 4 + lane] = given[4 + lane];
    }
    return Read::fine;
}

void Draw::triangle(const Corner (&corners)[3]) {
    Corner polygon[kMostCorners];
    const unsigned count = clip_triangle(corners, view_, polygon);
    if (count == 0) return;
    Spot spots[kMostCorners];
    for (unsigned n = 0; n < count; ++n) spots[n] = place(polygon[n], view_);
    for (unsigned n = 1; n + 1 < count; ++n) triangle(spots[0], spots[n], spots[n + 1]);
}

void Draw::triangle(const Spot& a, const Spot& b, const Spot& c) {
    const int64_t size = twice_area(a, b, c);
    if (size == 0 || (size > 0 && desc_.cull == Cull::clockwise) || (size < 0 && desc_.cull == Cull::counter_clockwise)) return;
    const Spot& second = size > 0 ? b : c;
    const Spot& third = size > 0 ? c : b;
    const Cover cover(a, second, third);
    const Between between(a, second, third);
    const Area box = cover.box().within(area_);
    if (box.empty()) return;
    double shares[4][2];
    if (!blocks_) {
        for (int32_t y = box.top; y < box.bottom; ++y) {
            bool inside = false;
            for (int32_t x = box.left; x < box.right; ++x) {
                if (cover.covers(x, y)) {
                    inside = true;
                    cover.shares(x, y, shares[0][0], shares[0][1]);
                    shade(between, x, y, 1, shares);
                } else if (inside) {
                    break;                         // a row meets a triangle once
                }
            }
        }
        return;
    }
    for (int32_t y = box.top & ~1; y < box.bottom; y += 2) {
        for (int32_t x = box.left & ~1; x < box.right; x += 2) {
            unsigned wanted = 0;
            for (unsigned p = 0; p < 4; ++p) {
                const int32_t px = x + int32_t(p & 1), py = y + int32_t(p >> 1);
                if (box.has(px, py) && cover.covers(px, py)) wanted |= 1u << p;
            }
            if (!wanted) continue;
            for (unsigned p = 0; p < 4; ++p) cover.shares(x + int32_t(p & 1), y + int32_t(p >> 1), shares[p][0], shares[p][1]);
            shade(between, x, y, wanted, shares);
        }
    }
}

void Draw::line(Corner a, Corner b) {
    if (!clip_line(a, b, view_)) return;
    const Spot from = place(a, view_), to = place(b, view_);
    const Between between(from, to, from);
    line_pixels(from, to, area_, pixels_);
    for (const Pixel& pixel : pixels_) {
        const int32_t x = blocks_ ? pixel.x & ~1 : pixel.x, y = blocks_ ? pixel.y & ~1 : pixel.y;
        double shares[4][2] = {};
        for (unsigned p = 0; p < runner_.pixels(); ++p) shares[p][0] = along(from, to, x + int32_t(p & 1), y + int32_t(p >> 1));
        shade(between, x, y, 1u << (unsigned(pixel.x - x) + 2 * unsigned(pixel.y - y)), shares);
    }
}

void Draw::point(const Corner& c) {
    if (!clip_point(c, view_)) return;
    const Spot spot = place(c, view_);
    const int64_t px = spot.x >> 8, py = spot.y >> 8;                    // the pixel that holds it
    if (!area_.has(px, py)) return;
    const int32_t x = blocks_ ? int32_t(px) & ~1 : int32_t(px), y = blocks_ ? int32_t(py) & ~1 : int32_t(py);
    const double shares[4][2] = {};
    shade(Between(spot, spot, spot), x, y, 1u << (unsigned(int32_t(px) - x) + 2 * unsigned(int32_t(py) - y)), shares);
}

void Draw::shade(const Between& between, int32_t left, int32_t top, unsigned wanted, const double (*shares)[2]) {
    float z[4] = {};
    const unsigned count = runner_.pixels();
    for (unsigned p = 0; p < count; ++p) {
        const int32_t x = left + int32_t(p & 1), y = top + int32_t(p >> 1);
        const Between::Here here = between.at(shares[p][0], shares[p][1]);
        z[p] = cut(float(here.z + desc_.depth.bias));
        if (early_ && (wanted >> p & 1) && !output_.passes(uint32_t(x), uint32_t(y), z[p])) wanted &= ~(1u << p);
        for (unsigned slot = kColor0; slot <= kExtra; ++slot) {
            if (!(program_.inputs >> slot & 1)) continue;
            float* values = runner_.input(p, Slot(slot));
            for (unsigned lane = 0; lane < 4; ++lane) values[lane] = between.value(here, slot * 4 + lane);
        }
        if (program_.inputs >> kPosition & 1) {
            float* position = runner_.input(p, kPosition);
            position[0] = float(x) + 0.5f;
            position[1] = float(y) + 0.5f;
            position[2] = z[p];
            position[3] = float(here.one_over_w);
        }
        if (program_.inputs >> kTarget & 1) {
            Four kept{0, 0, 0, 0};
            if (to_.color && uint32_t(x) < to_.width && uint32_t(y) < to_.height) kept = to_.color->load(0, uint32_t(x), uint32_t(y));
            std::copy(kept.begin(), kept.end(), runner_.input(p, kTarget));
        }
    }
    if (!wanted) return;
    wanted = runner_.run(wanted);
    for (unsigned p = 0; p < count; ++p) {
        if (!(wanted >> p & 1)) continue;
        const uint32_t x = uint32_t(left) + (p & 1), y = uint32_t(top) + (p >> 1);
        if (!early_ && !output_.passes(x, y, program_.writes_depth ? runner_.depth(p) : z[p])) continue;
        output_.write(x, y, runner_.color(p));
    }
}

}  // namespace nue::legacy::raster::software
