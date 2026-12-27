#include "geometry.hpp"

#include <algorithm>
#include <cmath>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {
constexpr double kReach = 1 << 18;                       // pixels; with kFarthest and 8 bits of fraction every place has less than 28 bits, and a product of two differences less than 57
constexpr double kLargest = 4 * kReach;                  // beyond what clipping leaves: only so that no rounding ever makes a number that does not fit
constexpr double kLeastW = 1e-20;                        // w > 0, so that nobody divides by zero

int64_t fixed(double pixels) { return int64_t(std::floor(std::clamp(pixels, -kLargest, kLargest) * 256 + 0.5)); }

// At least 0: the corner is on the side that is seen.
double distance(const Corner& c, unsigned plane, const View& view) {
    switch (plane) {
        case 0: return c.w - kLeastW;
        case 1: return c.z;
        case 2: return c.w - c.z;
        case 3: return c.x + view.reach_x() * c.w;
        case 4: return view.reach_x() * c.w - c.x;
        case 5: return c.y + view.reach_y() * c.w;
        default: return view.reach_y() * c.w - c.y;
    }
}

unsigned hidden_by(const Corner& c, const View& view) {
    unsigned planes = 0;
    for (unsigned n = 0; n < kPlanes; ++n) if (!(distance(c, n, view) >= 0)) planes |= 1u << n;
    return planes;
}

// Where the edge from a corner that is seen to one that is not meets the plane.
Corner cut_edge(const Corner& seen, double seen_distance, const Corner& hidden, double hidden_distance) {
    const double share = seen_distance / (seen_distance - hidden_distance);
    Corner c;
    c.x = seen.x + (hidden.x - seen.x) * share;
    c.y = seen.y + (hidden.y - seen.y) * share;
    c.z = seen.z + (hidden.z - seen.z) * share;
    c.w = seen.w + (hidden.w - seen.w) * share;
    for (unsigned n = 0; n < 16; ++n) c.values[n] = seen.values[n] + (hidden.values[n] - seen.values[n]) * share;
    return c;
}
}  // namespace

View::View(double x, double y, double width, double height)
    : x_(x), y_(y), width_(width), height_(height), reach_x_(kReach / width), reach_y_(kReach / height) {}

unsigned clip_triangle(const Corner (&in)[3], const View& view, Corner (&out)[kMostCorners]) {
    const unsigned hidden[3] = {hidden_by(in[0], view), hidden_by(in[1], view), hidden_by(in[2], view)};
    if (hidden[0] & hidden[1] & hidden[2]) return 0;
    std::copy(in, in + 3, out);
    unsigned count = 3;
    const unsigned planes = hidden[0] | hidden[1] | hidden[2];
    for (unsigned n = 0; n < kPlanes && count; ++n) {
        if (!(planes >> n & 1)) continue;
        Corner before[kMostCorners];
        std::copy(out, out + count, before);
        const unsigned corners = count;
        count = 0;
        for (unsigned i = 0; i < corners; ++i) {
            const Corner& a = before[i];
            const Corner& b = before[(i + 1) % corners];
            const double da = distance(a, n, view), db = distance(b, n, view);
            if (da >= 0 && count < kMostCorners) out[count++] = a;
            if ((da >= 0) != (db >= 0) && count < kMostCorners) out[count++] = da >= 0 ? cut_edge(a, da, b, db) : cut_edge(b, db, a, da);
        }
    }
    for (unsigned i = 0; i < count; ++i) if (!(out[i].w > 0)) return 0;       // a difference of large numbers that left nothing
    return count < 3 ? 0 : count;
}

bool clip_line(Corner& a, Corner& b, const View& view) {
    for (unsigned n = 0; n < kPlanes; ++n) {
        const double da = distance(a, n, view), db = distance(b, n, view);
        const bool a_seen = da >= 0, b_seen = db >= 0;
        if (!a_seen && !b_seen) return false;
        if (!a_seen) a = cut_edge(b, db, a, da);
        else if (!b_seen) b = cut_edge(a, da, b, db);
    }
    return a.w > 0 && b.w > 0;
}

bool clip_point(const Corner& c, const View& view) { return hidden_by(c, view) == 0; }

Spot place(const Corner& c, const View& view) {
    Spot s;
    s.x = fixed(view.x_of(c));
    s.y = fixed(view.y_of(c));
    s.z = c.z / c.w;
    s.one_over_w = 1 / c.w;
    s.corner = &c;
    return s;
}

}  // namespace nue::legacy::raster::software
