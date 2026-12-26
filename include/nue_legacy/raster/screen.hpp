// Shows a picture that the CPU made: consoles whose video chip is drawn in software (PlayStation, Saturn, Game Boy), and frame buffers that a game wrote itself.
#pragma once

#include "nue_legacy/raster/device.hpp"

namespace nue::legacy::raster {

class Screen {
public:
    explicit Screen(Device& device) : device_(device) {}
    ~Screen() { if (texture_) device_.destroy(texture_); }
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;
    // Uploads `pixels` (rows of `pitch` bytes) and presents them. The texture is kept while size and format stay the same.
    void show(uint32_t width, uint32_t height, Format format, const void* pixels, uint32_t pitch, const PresentDesc& desc = {}) {
        if (!texture_ || width != width_ || height != height_ || format != format_) {
            if (texture_) device_.destroy(texture_);
            texture_ = device_.create_texture({width, height, 1, format, false});
            width_ = width;
            height_ = height;
            format_ = format;
        }
        if (!texture_) return;
        device_.update_texture(texture_, 0, {}, pixels, pitch);
        device_.present(texture_, desc);
    }
private:
    Device& device_;
    Texture texture_;
    uint32_t width_ = 0, height_ = 0;
    Format format_ = Format::rgba8;
};

}  // namespace nue::legacy::raster
