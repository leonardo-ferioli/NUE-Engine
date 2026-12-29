// The textures of a layer, the frame buffers that passes draw to, and the textures that the device itself needs for a moment: copies of a target, uploads on their way, what is read back.
#pragma once

#include "formats.hpp"
#include "nue_legacy/raster/device.hpp"

#include <bgfx/bgfx.h>

#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nue::legacy::raster::gpu {

struct Image {
    TextureDesc desc;
    bgfx::TextureHandle handle = BGFX_INVALID_HANDLE;
    uint32_t used = 0;                                         // the last frame in which a view touches it (Frame::now)
};

enum class Purpose : uint8_t {
    copy,                                                      // something is copied there and then read by a program
    target,                                                    // is drawn to, and copied to
    upload,                                                    // is filled from memory. That happens before the frame's views, so one of these is filled once in a frame
    read_back                                                  // is copied to, and then read by the processor
};

class Textures {
public:
    explicit Textures(const Formats& formats) : formats_(formats) {}
    ~Textures() { stop(); }
    void stop();

    uint32_t create(const TextureDesc& desc);                  // 0 when bgfx has no room
    Image* find(uint32_t id);
    void destroy(uint32_t id);

    // The frame buffer of these two, of which one may be invalid. It lives as long as they do.
    bgfx::FrameBufferHandle buffer(bgfx::TextureHandle color, bgfx::TextureHandle depth);

    // A texture of at least this size. It is the caller's until the next begin_operation(). Invalid when bgfx has no room.
    struct Scratch { bgfx::TextureHandle handle = BGFX_INVALID_HANDLE; uint32_t width = 0, height = 0; };
    Scratch scratch(Purpose purpose, bgfx::TextureFormat::Enum format, uint32_t width, uint32_t height, uint32_t now, bool exact = false);
    // It is still read in this frame, a later one than that in which it was asked for.
    void still_used(bgfx::TextureHandle handle, uint32_t now);
    // `keep`: how many may stay between operations.
    void begin_operation(uint32_t now, uint32_t keep);

    bgfx::TextureHandle zeros();                               // one texel of nothing: what a program reads where no texture is

private:
    struct Entry {
        Purpose purpose;
        bgfx::TextureFormat::Enum format;
        Scratch texture;
        uint32_t frame = 0;                                    // the last one that uses it
        uint64_t operation = 0;
    };
    void forget_buffers(bgfx::TextureHandle handle);

    const Formats& formats_;
    std::unordered_map<uint32_t, Image> images_;               // their places stay where they are while others come and go
    uint32_t next_ = 1;
    std::map<std::pair<uint16_t, uint16_t>, bgfx::FrameBufferHandle> buffers_;
    std::vector<Entry> scratch_;
    uint64_t operation_ = 1;
    bgfx::TextureHandle zeros_ = BGFX_INVALID_HANDLE;
};

}  // namespace nue::legacy::raster::gpu
