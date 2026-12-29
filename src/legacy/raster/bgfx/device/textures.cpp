#include "textures.hpp"

#include <algorithm>

namespace nue::legacy::raster::gpu {

namespace {

// Sizes in steps, so that uploads of many sizes share a few textures.
uint32_t step(uint32_t size) { return (size + 63) / 64 * 64; }

}  // namespace

void Textures::stop() {
    for (auto& [key, buffer] : buffers_) bgfx::destroy(buffer);
    buffers_.clear();
    for (auto& [id, image] : images_) bgfx::destroy(image.handle);
    images_.clear();
    for (Entry& e : scratch_) bgfx::destroy(e.texture.handle);
    scratch_.clear();
    if (bgfx::isValid(zeros_)) bgfx::destroy(zeros_);
    zeros_ = BGFX_INVALID_HANDLE;
}

uint32_t Textures::create(const TextureDesc& desc) {
    const bool depth = desc.format == Format::depth;
    uint64_t flags = BGFX_TEXTURE_BLIT_DST;
    if (desc.target || depth) flags |= BGFX_TEXTURE_RT;
    if (desc.levels > 1) flags |= BGFX_TEXTURE_MIP_COUNT(desc.levels);
    Image image;
    image.desc = desc;
    image.handle = bgfx::createTexture2D(uint16_t(desc.width), uint16_t(desc.height), desc.levels > 1, 1, formats_.of(desc.format), flags);
    if (!bgfx::isValid(image.handle)) return 0;
    images_.emplace(next_, image);
    return next_++;
}

Image* Textures::find(uint32_t id) {
    const auto it = images_.find(id);
    return it == images_.end() ? nullptr : &it->second;
}

void Textures::destroy(uint32_t id) {
    const auto it = images_.find(id);
    if (it == images_.end()) return;
    forget_buffers(it->second.handle);
    bgfx::destroy(it->second.handle);                          // after the frame that uses it
    images_.erase(it);
}

void Textures::forget_buffers(bgfx::TextureHandle handle) {
    for (auto it = buffers_.begin(); it != buffers_.end();) {
        if (it->first.first == handle.idx || it->first.second == handle.idx) {
            bgfx::destroy(it->second);
            it = buffers_.erase(it);
        } else {
            ++it;
        }
    }
}

bgfx::FrameBufferHandle Textures::buffer(bgfx::TextureHandle color, bgfx::TextureHandle depth) {
    const auto key = std::make_pair(color.idx, depth.idx);
    if (const auto known = buffers_.find(key); known != buffers_.end()) return known->second;
    bgfx::Attachment attachments[2];
    uint8_t count = 0;
    if (bgfx::isValid(color)) attachments[count++].init(color, bgfx::Access::Write, 0, 1, 0, BGFX_ATTACHMENT_NONE);
    if (bgfx::isValid(depth)) attachments[count++].init(depth, bgfx::Access::Write, 0, 1, 0, BGFX_ATTACHMENT_NONE);
    const bgfx::FrameBufferHandle made = bgfx::createFrameBuffer(count, attachments, false);
    if (bgfx::isValid(made)) buffers_.emplace(key, made);
    return made;
}

Textures::Scratch Textures::scratch(Purpose purpose, bgfx::TextureFormat::Enum format, uint32_t width, uint32_t height, uint32_t now, bool exact) {
    if (!exact) {
        width = step(width);
        height = step(height);
    }
    for (Entry& e : scratch_) {
        if (e.purpose != purpose || e.format != format || e.texture.width != width || e.texture.height != height || e.operation == operation_ || (purpose == Purpose::upload && e.frame == now)) continue;
        e.operation = operation_;
        e.frame = now;
        return e.texture;
    }
    uint64_t flags = BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_POINT;
    if (purpose != Purpose::upload) flags |= BGFX_TEXTURE_BLIT_DST;
    if (purpose == Purpose::target) flags |= BGFX_TEXTURE_RT;
    if (purpose == Purpose::read_back) flags |= BGFX_TEXTURE_READ_BACK;
    Entry e{purpose, format, {}, now, operation_};
    e.texture = {bgfx::createTexture2D(uint16_t(width), uint16_t(height), false, 1, format, flags), width, height};
    if (bgfx::isValid(e.texture.handle)) scratch_.push_back(e);
    return e.texture;
}

void Textures::still_used(bgfx::TextureHandle handle, uint32_t now) {
    for (Entry& e : scratch_) if (e.texture.handle.idx == handle.idx) e.frame = now;
}

void Textures::begin_operation(uint32_t now, uint32_t keep) {
    ++operation_;
    if (scratch_.size() <= keep) return;
    // The ones that rested longest go. What this frame uses stays: a copy that is needed again would only be made again.
    std::stable_sort(scratch_.begin(), scratch_.end(), [](const Entry& a, const Entry& b) { return a.operation > b.operation; });
    while (scratch_.size() > keep && scratch_.back().frame != now) {
        forget_buffers(scratch_.back().texture.handle);
        bgfx::destroy(scratch_.back().texture.handle);
        scratch_.pop_back();
    }
}

bgfx::TextureHandle Textures::zeros() {
    if (!bgfx::isValid(zeros_)) {
        const bgfx::Memory* nothing = bgfx::alloc(4);
        std::fill_n(nothing->data, 4, uint8_t(0));
        zeros_ = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_NONE, nothing);
    }
    return zeros_;
}

}  // namespace nue::legacy::raster::gpu
