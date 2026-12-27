#include "geometry.hpp"

#include <algorithm>
#include <cstdlib>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {
constexpr int64_t kOne = 256, kHalf = 128;               // a pixel in the units of Spot

int64_t floor_div(int64_t a, int64_t b) {                // b > 0
    const int64_t q = a / b;
    return a % b < 0 ? q - 1 : q;
}
int64_t pixel_of(int64_t at) { return floor_div(at, kOne); }

bool in_diamond(int64_t x, int64_t y) {
    const int64_t from_x = x - (pixel_of(x) * kOne + kHalf), from_y = y - (pixel_of(y) * kOne + kHalf);
    return std::abs(from_x) + std::abs(from_y) < kHalf;
}
}  // namespace

Area Area::within(const Area& o) const { return {std::max(left, o.left), std::max(top, o.top), std::min(right, o.right), std::min(bottom, o.bottom)}; }

int64_t twice_area(const Spot& a, const Spot& b, const Spot& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

Cover::Cover(const Spot& a, const Spot& b, const Spot& c) : area_(double(twice_area(a, b, c))) {
    const Spot* corners[3] = {&a, &b, &c};
    for (unsigned n = 0; n < 3; ++n) {
        const Spot& from = *corners[n];
        const Spot& to = *corners[(n + 1) % 3];
        Edge& e = edges_[n];
        e.x = from.x;
        e.y = from.y;
        e.dx = to.x - from.x;
        e.dy = to.y - from.y;
        e.mine = e.dy < 0 || (e.dy == 0 && e.dx > 0);     // clockwise with y downwards: left edges go up, the top one goes to the right
    }
    box_.left = int32_t(pixel_of(std::min({a.x, b.x, c.x})));
    box_.top = int32_t(pixel_of(std::min({a.y, b.y, c.y})));
    box_.right = int32_t(pixel_of(std::max({a.x, b.x, c.x})) + 1);
    box_.bottom = int32_t(pixel_of(std::max({a.y, b.y, c.y})) + 1);
}

bool Cover::covers(int32_t x, int32_t y) const {
    const int64_t px = x * kOne + kHalf, py = y * kOne + kHalf;
    for (const Edge& e : edges_) {
        const int64_t side = e.side(px, py);
        if (side < 0 || (side == 0 && !e.mine)) return false;
    }
    return true;
}

void Cover::shares(int32_t x, int32_t y, double& second, double& third) const {
    const int64_t px = x * kOne + kHalf, py = y * kOne + kHalf;
    second = double(edges_[2].side(px, py)) / area_;       // the edge from the third corner to the first lies opposite to the second
    third = double(edges_[0].side(px, py)) / area_;
}

void line_pixels(const Spot& a, const Spot& b, const Area& area, std::vector<Pixel>& out) {
    out.clear();
    // `m` is the axis along which the line is longer, `n` the other one. On m it meets the middle of each pixel once, and enters the diamond there of the pixel whose row (on n) it is in: a line this flat
    // cannot enter a diamond without crossing its diagonal, but for the two that its ends lie in.
    const bool steep = std::abs(b.y - a.y) > std::abs(b.x - a.x);
    const int64_t m0 = steep ? a.y : a.x, n0 = steep ? a.x : a.y, m1 = steep ? b.y : b.x, n1 = steep ? b.x : b.y;
    const int64_t length = std::abs(m1 - m0);
    if (length == 0) return;                               // both ends in one place: it goes nowhere
    const int64_t direction = m1 > m0 ? 1 : -1, first = pixel_of(m0), last = pixel_of(m1);
    const int64_t from = std::max<int64_t>(std::min(first, last), steep ? area.top : area.left);
    const int64_t to = std::min<int64_t>(std::max(first, last) + 1, steep ? area.bottom : area.right);
    for (int64_t m = from; m < to; ++m) {
        const int64_t way = (m * kOne + kHalf - m0) * direction;
        int64_t n;
        if (way >= 0 && way < length) n = floor_div(n0 * length + (n1 - n0) * way, length * kOne);
        else if (m == first && in_diamond(a.x, a.y)) n = pixel_of(n0);
        else continue;
        if (m == last && in_diamond(b.x, b.y) && n == pixel_of(n1)) continue;
        const Pixel pixel = steep ? Pixel{int32_t(n), int32_t(m)} : Pixel{int32_t(m), int32_t(n)};
        if (area.has(pixel.x, pixel.y)) out.push_back(pixel);
    }
}

double along(const Spot& a, const Spot& b, int32_t x, int32_t y) {
    const int64_t dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
    if (length == 0) return 0;
    return double((x * kOne + kHalf - a.x) * dx + (y * kOne + kHalf - a.y) * dy) / double(length);
}

Between::Between(const Spot& first, const Spot& second, const Spot& third)
    : first_(first), second_(second), third_(third), flat_(first.one_over_w == second.one_over_w && first.one_over_w == third.one_over_w) {}

Between::Here Between::at(double second, double third) const {
    Here here;
    const double to_second = second * (second_.z - first_.z), to_third = third * (third_.z - first_.z);
    here.z = first_.z + to_second + to_third;
    here.one_over_w = first_.one_over_w;
    here.second = second;
    here.third = third;
    if (!flat_) {
        const double w_second = second * second_.one_over_w, w_third = third * third_.one_over_w;
        here.one_over_w = (1 - second - third) * first_.one_over_w + w_second + w_third;
        here.second = w_second / here.one_over_w;
        here.third = w_third / here.one_over_w;
    }
    return here;
}

}  // namespace nue::legacy::raster::software
