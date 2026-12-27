// From vertices to pixels: clipping in clip space, places on the target in 1/256 of a pixel, which pixels a triangle, a line or a point covers, and what is between its corners.
#pragma once

#include "numbers.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::raster::software {

// A vertex, or a place that clipping made on an edge. `values`: color0, color1, texcoord, extra.
struct Corner { double x = 0, y = 0, z = 0, w = 1; double values[16] = {}; };

struct Area {                                                          // of pixels; right and bottom are outside
    int32_t left = 0, top = 0, right = 0, bottom = 0;
    bool empty() const { return left >= right || top >= bottom; }
    bool has(int64_t x, int64_t y) const { return x >= left && x < right && y >= top && y < bottom; }
    Area within(const Area& o) const;
};

// The viewport, in pixels. It lies within kFarthest pixels of the target's corner in every direction, so that whole numbers of 64 bits hold every product.
class View {
public:
    static constexpr int32_t kFarthest = 32768;
    View(double x, double y, double width, double height);
    // How far out, as a multiple of w, places may be: about kReach pixels. Clipping there keeps numbers small; the edges of the picture are kept by Area.
    double reach_x() const { return reach_x_; }
    double reach_y() const { return reach_y_; }
    double x_of(const Corner& c) const { return x_ + (c.x / c.w * 0.5 + 0.5) * width_; }
    double y_of(const Corner& c) const { return y_ + (0.5 - c.y / c.w * 0.5) * height_; }
private:
    double x_, y_, width_, height_, reach_x_, reach_y_;
};

// What is seen of a primitive: w > 0, 0 <= z <= w, and not farther out than View reaches. A place on an edge is always calculated from the end that is seen, so two triangles that share the edge get the same.
inline constexpr unsigned kPlanes = 7, kMostCorners = 3 + kPlanes;
unsigned clip_triangle(const Corner (&in)[3], const View& view, Corner (&out)[kMostCorners]);       // the number of corners of the polygon, 0 when nothing is left
bool clip_line(Corner& a, Corner& b, const View& view);
bool clip_point(const Corner& c, const View& view);

// A corner on the target. x and y in 1/256 of a pixel, to the nearest.
struct Spot {
    int64_t x = 0, y = 0;
    double z = 0, one_over_w = 1;
    const Corner* corner = nullptr;                                    // for `values`
};
Spot place(const Corner& corner, const View& view);

// Twice the area. Above 0: the corners go clockwise as seen on the screen.
int64_t twice_area(const Spot& a, const Spot& b, const Spot& c);

// The pixels of a triangle: those whose centre is inside, or on a top or left edge. The corners go clockwise.
class Cover {
public:
    Cover(const Spot& a, const Spot& b, const Spot& c);
    bool covers(int32_t x, int32_t y) const;
    // How much of the second and third corner is at the centre of a pixel (of the first: the rest), also outside the triangle.
    void shares(int32_t x, int32_t y, double& second, double& third) const;
    Area box() const { return box_; }
private:
    struct Edge {
        int64_t x = 0, y = 0, dx = 0, dy = 0;
        bool mine = false;                                             // a top or left edge: a centre exactly on it is inside
        int64_t side(int64_t px, int64_t py) const { return dx * (py - y) - dy * (px - x); }           // above 0: on the inner side
    };
    Edge edges_[3];
    double area_;
    Area box_;
};

struct Pixel { int32_t x = 0, y = 0; friend bool operator==(const Pixel&, const Pixel&) = default; };

// The pixels of a line one pixel wide, by the diamond rule of Vulkan, OpenGL and Direct3D: those whose diamond (|x| + |y| < 1/2 around the centre) the line enters, but for the one that it ends in. So a
// chain of lines draws every pixel once.
void line_pixels(const Spot& a, const Spot& b, const Area& area, std::vector<Pixel>& out);
// How far the centre of a pixel is along the line: 0 at a, 1 at b.
double along(const Spot& a, const Spot& b, int32_t x, int32_t y);

// What is between three corners (a line has the first one twice, a point three times). The shares are those on the target; perspective is corrected here.
class Between {
public:
    struct Here { double z = 0, one_over_w = 1, second = 0, third = 0; };
    Between(const Spot& first, const Spot& second, const Spot& third);
    Here at(double second, double third) const;
    float value(const Here& here, unsigned n) const {
        const double from = first_.corner->values[n];
        const double to_second = here.second * (second_.corner->values[n] - from), to_third = here.third * (third_.corner->values[n] - from);
        return float(from + to_second + to_third);                     // where all corners have the same value, exactly that
    }
private:
    Spot first_, second_, third_;
    bool flat_;                                                        // one w: nothing to correct
};

}  // namespace nue::legacy::raster::software
