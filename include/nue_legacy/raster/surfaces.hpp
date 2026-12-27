// Pictures that live in guest memory. On these consoles a texture, a palette, a frame buffer and a depth buffer are addresses: a game draws into memory that it then uses as a texture, writes a texture
// with the CPU, reads a frame back. These two keep track of what the device has a copy of. They know addresses and sizes; formats and how pixels lie in memory are the layer's business.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <functional>
#include <map>
#include <memory>

namespace nue::legacy::raster {

// A hash of memory: FNV-1a over words of 64 bits. What TextureCache compares; a layer makes the part of a key that stands for a palette with it. `start`: the hash of what comes before.
uint64_t hash_memory(std::span<const uint8_t> bytes, uint64_t start = 0xCBF29CE484222325ull);

struct Image {
    uint32_t width = 0, height = 0;
    Format format = Format::rgba8;
    std::vector<uint8_t> pixels;                       // rows without padding; level 0, then the smaller ones
    uint32_t levels = 1;
};

// Textures decoded from guest memory. The key says everything that changes the decoded picture except the bytes: format, size, stride, palette's hash. The bytes are hashed when memory they lie in was written
// since the last look (wrote), or on every first use in a frame when the layer cannot know who writes (check_every_frame).
class TextureCache {
public:
    // What was used in the last `keep_frames` frames stays, whatever the budget says.
    TextureCache(Device& device, uint64_t budget_bytes, bool check_every_frame, uint32_t keep_frames = 2);
    ~TextureCache();
    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    // `memory`: the bytes of the texture as they are now, at guest address `address`. `decode` is called when the device does not have the picture yet. The texture is the cache's: it lives at least until
    // end_frame(). None when `decode` gives an empty image, or one that the device does not take: remembered as well, so nobody asks again while the bytes are the same.
    Texture get(uint64_t key, uint32_t address, std::span<const uint8_t> memory, const std::function<Image()>& decode);
    void wrote(uint32_t address, uint32_t bytes);
    void end_frame();                                  // forgets what was not used for some frames while the budget is exceeded
    void clear();
    uint64_t used() const { return used_; }            // device bytes
    size_t pictures() const { return entries_.size(); }
private:
    struct Entry;
    struct Place { Entry* entry = nullptr; uint32_t looked = 0; bool written = false; };      // memory that held this picture when somebody looked, in frame `looked`
    Entry& make(uint64_t key, uint64_t hash, size_t size, const std::function<Image()>& decode);
    Texture upload(const Image& image, uint64_t& device_bytes);
    Device& device_;
    uint64_t budget_, used_ = 0;
    uint32_t frame_ = 0;
    bool every_frame_;
    uint32_t keep_frames_;
    std::multimap<uint64_t, std::unique_ptr<Entry>> entries_;
    std::multimap<uint32_t, Place> places_;            // by address
    size_t largest_ = 0;                               // no place is longer: wrote() begins to look this far before the address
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
// A target stands for `height` whole rows of `stride` bytes. Every call that may make a texture larger (at) comes outside a pass. A Target& is good until the layout of its address changes, or clear().
class TargetPool {
public:
    explicit TargetPool(Device& device, float scale = 1);
    ~TargetPool();
    TargetPool(const TargetPool&) = delete;
    TargetPool& operator=(const TargetPool&) = delete;
    // The target at this address, made (stale) or made larger when needed. Changing the layout of an address forgets the old one, after `leaving` had a chance to write it back.
    Target& at(uint32_t address, uint32_t stride, uint32_t width, uint32_t height, uint32_t layout);
    // The target whose memory holds `address`, the most recently used first; null when none does. `row` and `column` (bytes) get where in it.
    Target* containing(uint32_t address, uint32_t* row = nullptr, uint32_t* column = nullptr);
    // The layer drew to it: the device's pixels are the newest of that memory, and what other targets have of it is old, as after wrote().
    void drew(Target& target);
    // The CPU or a transfer wrote guest memory: the targets there become stale. One that was drawn and is only partly overwritten stays `drawn` as well, each newer in its part: call reading() before such a
    // write, then nothing is lost.
    void wrote(uint32_t address, uint32_t bytes);
    // Calls `f` for every drawn target that touches the range, before the CPU or a transfer reads it: `f` reads the pixels back into guest memory, and the target is no longer `drawn`. Where targets overlap
    // the one used last comes last.
    void reading(uint32_t address, uint32_t bytes, const std::function<void(Target&)>& f);
    std::function<void(Target&)> leaving;              // only for targets that are `drawn`
    // A target that was not stale got larger: what it had is still there, the rest is blank (colour 0, depth 1, stencil 0) and guest memory knows it. Whoever wants it loads it here.
    std::function<void(Target&, uint32_t old_width, uint32_t old_height)> grown;
    // The device's format for a layout. Empty: rgba8. `depth` is always Format::depth.
    std::function<Format(uint32_t layout)> color_format;
    void end_frame() { ++frame_; }
    void clear();                                      // asks nobody: call reading(0, ~0u, ...) before when guest memory should have the pixels
    size_t size() const { return targets_.size(); }
private:
    bool make_textures(Target& target);
    void grow(Target& target, uint32_t width, uint32_t height);
    void overwritten(uint32_t address, uint64_t bytes, const Target* by);
    void release(Target& target);
    Device& device_;
    float scale_;
    uint32_t frame_ = 0;
    std::vector<std::unique_ptr<Target>> targets_;     // the one used last first
};

}  // namespace nue::legacy::raster
