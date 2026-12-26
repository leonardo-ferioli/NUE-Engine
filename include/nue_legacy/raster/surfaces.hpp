// Pictures that live in guest memory. On these consoles a texture, a palette, a frame buffer and a depth buffer are addresses: a game draws into memory that it then uses as a texture, writes a texture
// with the CPU, reads a frame back. These two keep track of what the device has a copy of. They know addresses and sizes; formats and how pixels lie in memory are the layer's business.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <functional>
#include <map>
#include <memory>

namespace nue::legacy::raster {

struct Image { uint32_t width = 0, height = 0; Format format = Format::rgba8; std::vector<uint8_t> pixels; };       // rows without padding

// Textures decoded from guest memory. The key says everything that changes the decoded picture except the bytes: format, size, stride, palette's hash. The bytes are hashed when memory they lie in was written
// since the last look (wrote), or on every first use in a frame when the layer cannot know who writes (check_every_frame).
class TextureCache {
public:
    TextureCache(Device& device, uint64_t budget_bytes, bool check_every_frame);
    ~TextureCache();
    // `memory`: the bytes of the texture as they are now, at guest address `address`. `decode` is called when the device does not have the picture yet.
    Texture get(uint64_t key, uint32_t address, std::span<const uint8_t> memory, const std::function<Image()>& decode);
    void wrote(uint32_t address, uint32_t bytes);
    void end_frame();                                  // forgets what was not used for some frames while the budget is exceeded
    void clear();
private:
    struct Entry;
    Device& device_;
    uint64_t budget_, used_ = 0;
    uint32_t frame_ = 0;
    bool every_frame_;
    std::multimap<uint64_t, std::unique_ptr<Entry>> entries_;
};

// Render targets by the guest memory they stand for.
struct Target {
    uint32_t address = 0, stride = 0;                  // bytes per row in guest memory
    uint32_t width = 0, height = 0;                    // pixels
    uint32_t layout = 0;                               // the layer's own number for the pixel format in guest memory
    Texture color, depth;
    float scale = 1;                                   // device pixels per guest pixel
    bool drawn = false;                                // the device's pixels are newer than guest memory
    bool stale = true;                                 // guest memory is newer than the device's pixels
    uint32_t last_used = 0;
};
class TargetPool {
public:
    explicit TargetPool(Device& device, float scale = 1);
    ~TargetPool();
    // The target at this address, made (stale) or made larger when needed. Changing the layout of an address forgets the old one, after `leaving` had a chance to write it back.
    Target& at(uint32_t address, uint32_t stride, uint32_t width, uint32_t height, uint32_t layout);
    // The target whose memory holds `address`, the most recently used first; null when none does. `row` and `column` (bytes) get where in it.
    Target* containing(uint32_t address, uint32_t* row = nullptr, uint32_t* column = nullptr);
    void wrote(uint32_t address, uint32_t bytes);      // the CPU or a transfer wrote guest memory: the targets there become stale
    // Calls `f` for every drawn target that touches the range, before the CPU or a transfer reads it: `f` reads the pixels back into guest memory, and the target is no longer `drawn`.
    void reading(uint32_t address, uint32_t bytes, const std::function<void(Target&)>& f);
    std::function<void(Target&)> leaving;
    void end_frame() { ++frame_; }
    void clear();
private:
    void release(Target& target);
    Device& device_;
    float scale_;
    uint32_t frame_ = 0;
    std::vector<std::unique_ptr<Target>> targets_;
};

}  // namespace nue::legacy::raster
