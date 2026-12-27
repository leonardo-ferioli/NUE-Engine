#include "nue_legacy/raster/surfaces.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::raster {

namespace {
uint64_t bytes_of(const Target& t) { return uint64_t(t.stride) * t.height; }
bool touches(const Target& t, uint32_t address, uint64_t bytes) { return address < t.address + bytes_of(t) && t.address < address + bytes; }

uint32_t device_pixels(uint32_t pixels, float scale) { return std::max(1u, uint32_t(std::ceil(double(pixels) * scale))); }
Rect device_area(uint32_t width, uint32_t height, float scale) { return {0, 0, int32_t(device_pixels(width, scale)), int32_t(device_pixels(height, scale))}; }
}  // namespace

TargetPool::TargetPool(Device& device, float scale) : device_(device), scale_(scale > 0 ? scale : 1.0f) {}
TargetPool::~TargetPool() { clear(); }

Target& TargetPool::at(uint32_t address, uint32_t stride, uint32_t width, uint32_t height, uint32_t layout) {
    const auto found = std::find_if(targets_.begin(), targets_.end(), [&](const auto& t) { return t->address == address; });
    if (found != targets_.end()) {
        std::rotate(targets_.begin(), found, found + 1);
        Target& target = *targets_.front();
        if (target.layout == layout && target.stride == stride) {
            if (width > target.width || height > target.height) grow(target, std::max(width, target.width), std::max(height, target.height));
            target.last_used = frame_;
            return target;
        }
        if (target.drawn && leaving) leaving(target);
        release(target);
        targets_.erase(targets_.begin());
    }
    auto made = std::make_unique<Target>();
    made->address = address;
    made->stride = stride;
    made->width = width;
    made->height = height;
    made->layout = layout;
    made->scale = scale_;
    made->last_used = frame_;
    make_textures(*made);                                      // when the device has none, its handles say so
    targets_.insert(targets_.begin(), std::move(made));
    return *targets_.front();
}

bool TargetPool::make_textures(Target& t) {
    const Rect size = device_area(t.width, t.height, t.scale);
    t.color = device_.create_texture({uint32_t(size.width), uint32_t(size.height), 1, color_format ? color_format(t.layout) : Format::rgba8, true});
    t.depth = device_.create_texture({uint32_t(size.width), uint32_t(size.height), 1, Format::depth, true});
    if (t.color && t.depth) return true;
    release(t);
    return false;
}

void TargetPool::grow(Target& t, uint32_t width, uint32_t height) {
    Target larger = t;
    larger.width = width;
    larger.height = height;
    if (!make_textures(larger)) return;                        // the device said why: the target stays as large as it is
    const bool has_pixels = t.color && (t.drawn || !t.stale);
    if (has_pixels) {
        PassDesc blank;
        blank.color = larger.color;
        blank.depth = larger.depth;
        blank.color_load = blank.depth_load = blank.stencil_load = Load::clear;
        device_.begin_pass(blank);
        device_.end_pass();
        const Rect old = device_area(t.width, t.height, t.scale);
        device_.copy(larger.color, old, t.color, old, Filter::point);
        device_.copy(larger.depth, old, t.depth, old, Filter::point);
    }
    const uint32_t old_width = t.width, old_height = t.height;
    release(t);
    t = larger;
    if (has_pixels && !t.stale && grown) grown(t, old_width, old_height);
}

Target* TargetPool::containing(uint32_t address, uint32_t* row, uint32_t* column) {
    for (const auto& t : targets_) {
        if (!touches(*t, address, 1)) continue;
        if (row) *row = (address - t->address) / t->stride;
        if (column) *column = (address - t->address) % t->stride;
        return t.get();
    }
    return nullptr;
}

void TargetPool::overwritten(uint32_t address, uint64_t bytes, const Target* by) {
    if (bytes == 0) return;
    for (const auto& t : targets_) {
        if (t.get() == by || !touches(*t, address, bytes)) continue;
        t->stale = true;
        if (address <= t->address && t->address + bytes_of(*t) <= address + bytes) t->drawn = false;                  // nothing of it is left
    }
}

void TargetPool::drew(Target& target) {
    target.drawn = true;
    overwritten(target.address, bytes_of(target), &target);
}

void TargetPool::wrote(uint32_t address, uint32_t bytes) { overwritten(address, bytes, nullptr); }

void TargetPool::reading(uint32_t address, uint32_t bytes, const std::function<void(Target&)>& f) {
    if (bytes == 0) return;
    std::vector<Target*> touched;                              // f may look into the pool, but not call at()
    for (auto i = targets_.rbegin(); i != targets_.rend(); ++i) if ((*i)->drawn && touches(**i, address, bytes)) touched.push_back(i->get());
    for (Target* t : touched) {
        f(*t);
        t->drawn = false;
    }
}

void TargetPool::clear() {
    for (const auto& t : targets_) release(*t);
    targets_.clear();
}

void TargetPool::release(Target& t) {
    if (t.color) device_.destroy(t.color);
    if (t.depth) device_.destroy(t.depth);
    t.color = t.depth = {};
}

}  // namespace nue::legacy::raster
