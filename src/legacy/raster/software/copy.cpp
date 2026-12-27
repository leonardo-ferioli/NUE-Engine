#include "copy.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {

// Where the centre of pixel `i` of `to` comes from, on a row of `from` texels.
struct Place { uint32_t texel = 0, next = 0; float share = 0; };
Place from_where(int32_t i, int32_t to, int32_t from, Filter filter) {
    const double at = (double(i) + 0.5) * from / to;
    const int32_t last = from - 1;
    Place p;
    if (filter == Filter::point) {
        p.texel = p.next = uint32_t(std::min(int32_t(at), last));
        return p;
    }
    const double left = std::floor(at - 0.5);
    p.texel = uint32_t(std::clamp(int32_t(left), 0, last));
    p.next = uint32_t(std::clamp(int32_t(left) + 1, 0, last));
    p.share = float(at - 0.5 - left);
    return p;
}

}  // namespace

void copy_area(Surface& to, const Rect& to_area, const Surface& from, const Rect& from_area, Filter filter) {
    const uint32_t size = to.pixel_bytes();
    if (to.desc.format == from.desc.format && to_area.width == from_area.width && to_area.height == from_area.height) {
        const size_t row = size_t(to_area.width) * size;
        std::vector<uint8_t> kept(row * size_t(to_area.height));                   // the two may overlap in one texture
        for (int32_t y = 0; y < to_area.height; ++y) std::memcpy(kept.data() + size_t(y) * row, from.at(0, uint32_t(from_area.x), uint32_t(from_area.y + y)), row);
        for (int32_t y = 0; y < to_area.height; ++y) std::memcpy(to.at(0, uint32_t(to_area.x), uint32_t(to_area.y + y)), kept.data() + size_t(y) * row, row);
        return;
    }
    const Surface source = from;                                                   // likewise
    const bool depth = to.desc.format == Format::depth;
    if (depth) filter = Filter::point;
    const uint32_t left = uint32_t(from_area.x), top = uint32_t(from_area.y);
    for (int32_t y = 0; y < to_area.height; ++y) {
        const Place row = from_where(y, to_area.height, from_area.height, filter);
        for (int32_t x = 0; x < to_area.width; ++x) {
            const Place column = from_where(x, to_area.width, from_area.width, filter);
            const uint32_t to_x = uint32_t(to_area.x + x), to_y = uint32_t(to_area.y + y);
            if (depth) {
                to.set_depth_word(to_x, to_y, source.depth_word(left + column.texel, top + row.texel));
                continue;
            }
            Four color = source.load(0, left + column.texel, top + row.texel);
            if (filter == Filter::linear) {
                const Four right = source.load(0, left + column.next, top + row.texel), below = source.load(0, left + column.texel, top + row.next), across = source.load(0, left + column.next, top + row.next);
                for (unsigned c = 0; c < 4; ++c) {
                    const float upper = color[c] + (right[c] - color[c]) * column.share, lower = below[c] + (across[c] - below[c]) * column.share;
                    color[c] = upper + (lower - upper) * row.share;
                }
            }
            to.store(to_x, to_y, color);
        }
    }
}

}  // namespace nue::legacy::raster::software
