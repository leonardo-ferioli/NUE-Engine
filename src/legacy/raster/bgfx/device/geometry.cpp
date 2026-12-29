#include "geometry.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::raster::gpu {

namespace {

struct Edges { int64_t left, top, right, bottom; };
Edges edges(const Rect& r) { return {r.x, r.y, int64_t(r.x) + r.width, int64_t(r.y) + r.height}; }
Edges both(const Edges& a, const Edges& b) { return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)}; }
bool nothing(const Edges& e) { return e.left >= e.right || e.top >= e.bottom; }
Rect rect(const Edges& e) { return {int32_t(e.left), int32_t(e.top), int32_t(e.right - e.left), int32_t(e.bottom - e.top)}; }
bool empty(const Rect& r) { return r.width <= 0 || r.height <= 0; }

}  // namespace

Placement place(const Rect& viewport, const Rect& scissor, uint32_t width, uint32_t height, const ClipSpace& clip, float bias) {
    Placement p;
    const Rect all{0, 0, int32_t(width), int32_t(height)}, view = empty(viewport) ? all : viewport;
    Edges area = both(edges(all), edges(view));
    if (!empty(scissor)) area = both(area, edges(scissor));
    p.empty = nothing(area);
    if (p.empty) return p;
    p.area = p.scissor = rect(area);
    if (clip.upside_down) p.scissor.y = int32_t(height) - p.area.y - p.area.height;

    // From -1..1 of the viewport to -1..1 of the target, whose y grows upwards while the rows are counted from the top.
    const double w = width, h = height, up = clip.upside_down ? -1 : 1;
    p.vectors[0] = {float(view.width / w), float(up * view.height / h), float((2.0 * view.x + view.width) / w - 1), float(up * (1 - (2.0 * view.y + view.height) / h))};
    p.vectors[1] = clip.depth_from_minus_one ? Float4{2, -1, bias, 0} : Float4{1, 0, bias, 0};
    return p;
}

Rect touched(std::span<const Vertex> vertices, const Rect& viewport, const Rect& area) {
    double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
    for (const Vertex& v : vertices) {
        if (!(v.w > 0)) return area;
        const double x = viewport.x + (double(v.x) / v.w + 1) / 2 * viewport.width, y = viewport.y + (1 - double(v.y) / v.w) / 2 * viewport.height;
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    // One pixel more on each side: what a renderer rounds, and the pixels of points and lines that lie on an edge.
    auto within = [](double v, int32_t low, int32_t high) { return int64_t(std::clamp(v, double(low), double(high))); };
    const Edges e{within(std::floor(left) - 1, area.x, area.x + area.width), within(std::floor(top) - 1, area.y, area.y + area.height), within(std::ceil(right) + 1, area.x, area.x + area.width), within(std::ceil(bottom) + 1, area.y, area.y + area.height)};
    return nothing(e) ? Rect{} : rect(e);
}

bool bias_fits(std::span<const Vertex> vertices, float bias) {
    for (const Vertex& v : vertices) {
        const float moved = v.z + bias * v.w;
        if (!(v.w > 0 && v.z >= 0 && v.z <= v.w && moved >= 0 && moved <= v.w)) return false;
    }
    return true;
}

Primitives usable(Topology topology, std::span<const Vertex> vertices, std::span<const uint32_t> indices, std::vector<uint32_t>& kept) {
    const size_t each = topology == Topology::triangles ? 3 : topology == Topology::lines ? 2 : 1, given = indices.empty() ? vertices.size() : indices.size(), count = given - given % each;
    Primitives p;
    p.indices = indices.empty() ? indices : indices.first(count);
    p.count = uint32_t(count);
    auto finite = [](const Vertex& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w); };
    bool fine = std::all_of(vertices.begin(), vertices.end(), finite);
    for (size_t n = 0; n < p.indices.size(); ++n) if (p.indices[n] >= vertices.size()) p.beyond = true;
    if (fine && !p.beyond) return p;
    kept.clear();
    for (size_t n = 0; n < count; n += each) {
        bool good = true;
        for (size_t i = 0; i < each; ++i) {
            const size_t index = indices.empty() ? n + i : indices[n + i];
            good = good && index < vertices.size() && finite(vertices[index]);
        }
        for (size_t i = 0; good && i < each; ++i) kept.push_back(indices.empty() ? uint32_t(n + i) : indices[n + i]);
    }
    p.indices = kept;
    p.count = uint32_t(kept.size());
    return p;
}

Rect letterbox(uint32_t width, uint32_t height, float aspect) {
    if (!(aspect > 0) || !std::isfinite(aspect)) return {0, 0, int32_t(width), int32_t(height)};
    const double wide = std::min(double(width), double(height) * aspect), high = std::min(double(height), double(width) / aspect);
    const int32_t w = std::max(1, int32_t(std::lround(wide))), h = std::max(1, int32_t(std::lround(high)));
    return {(int32_t(width) - w) / 2, (int32_t(height) - h) / 2, w, h};
}

void centre_points(Vertex* vertices, size_t count, const Rect& viewport) {
    for (Vertex* v = vertices; v != vertices + count; ++v) {
        if (!(v->w > 0)) continue;
        const double x = std::floor((double(v->x) / v->w + 1) / 2 * viewport.width) + 0.5, y = std::floor((1 - double(v->y) / v->w) / 2 * viewport.height) + 0.5;
        v->x = float((x / viewport.width * 2 - 1) * v->w);
        v->y = float((1 - y / viewport.height * 2) * v->w);
    }
}

}  // namespace nue::legacy::raster::gpu
