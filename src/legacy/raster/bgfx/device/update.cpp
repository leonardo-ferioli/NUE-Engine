// Pixels from memory to a texture, and back.
#include "bgfx_device.hpp"

namespace nue::legacy::raster::gpu {

void BgfxDevice::update_texture(Texture texture, uint32_t level, Rect area, const void* pixels, uint32_t pitch) {
    Image* image = find(texture, "update_texture");
    if (!image) return;
    const TextureDesc& desc = image->desc;
    if (level >= desc.levels || !settle(area, extent(desc.width, level), extent(desc.height, level))) return complain("update_texture: outside the texture");
    const size_t row = size_t(area.width) * bytes_per_pixel(desc.format);
    if (!pixels || (pitch < row && area.height > 1)) return complain("update_texture: rows shorter than the rectangle, or no pixels");
    const bool depth = desc.format == Format::depth;
    if (depth && level != 0) return complain("update_texture: a depth buffer has only level 0 here");
    begin_operation();

    const bgfx::TextureFormat::Enum host = depth ? bgfx::TextureFormat::RGBA8 : formats_.of(desc.format);
    const uint32_t width = uint32_t(area.width), height = uint32_t(area.height), host_row = width * Formats::host_bytes(host);
    const bgfx::Memory* memory = bgfx::alloc(host_row * height);
    for (uint32_t y = 0; y < height; ++y) formats_.to_host(desc.format, static_cast<const uint8_t*>(pixels) + size_t(y) * pitch, memory->data + size_t(y) * host_row, width);

    // bgfx fills textures from memory before it draws anything of the frame. That is in order as long as nothing in this frame has touched the texture; after that the pixels go to a texture of their own, and
    // a copy brings them where they belong when it is their turn.
    if (!depth && image->used != frame_->now()) return bgfx::updateTexture2D(image->handle, 0, uint8_t(level), uint16_t(area.x), uint16_t(area.y), uint16_t(width), uint16_t(height), memory);
    frame_->make_room(0, 1);
    const Textures::Scratch way = textures_->scratch(Purpose::upload, host, width, height, frame_->now());
    if (!bgfx::isValid(way.handle)) return complain("update_texture: bgfx has no room for another texture");
    bgfx::updateTexture2D(way.handle, 0, 0, 0, 0, uint16_t(width), uint16_t(height), memory);
    const Rect all{0, 0, area.width, area.height};
    if (depth) {
        depth_from_words(*image, area, all_of(way.handle, way.width, way.height), all);
        textures_->still_used(way.handle, frame_->now());      // the draws may have begun another frame, and then this one must not be filled again in it
    } else blit(pass_.usable ? pass_.place.target : Target{}, image->handle, level, area.x, area.y, way.handle, all);
    image->used = frame_->now();
}

bool BgfxDevice::read_back(Texture texture, Rect area, void* pixels, uint32_t pitch) {
    if (pass_.open) return complain("read_back inside a pass"), false;
    Image* image = find(texture, "read_back");
    if (!image) return false;
    const TextureDesc& desc = image->desc;
    if (!settle(area, desc.width, desc.height)) return complain("read_back: a rectangle outside the texture"), false;
    const size_t row = size_t(area.width) * bytes_per_pixel(desc.format);
    if (!pixels || (pitch < row && area.height > 1)) return complain("read_back: rows shorter than the rectangle, or nowhere to write"), false;
    if (frame_->draws_nothing()) return false;
    begin_operation();

    const bool depth = desc.format == Format::depth;
    const bgfx::TextureFormat::Enum host = depth ? bgfx::TextureFormat::RGBA8 : formats_.of(desc.format);
    const bgfx::TextureHandle from = depth ? words_of(*image, area).handle : image->handle;
    frame_->make_room(0, 1);
    const Textures::Scratch way = textures_->scratch(Purpose::read_back, host, uint32_t(area.width), uint32_t(area.height), frame_->now());
    if (!bgfx::isValid(way.handle) || !bgfx::isValid(from)) return complain("read_back: bgfx has no room for another texture"), false;
    blit(Target{}, way.handle, 0, 0, 0, from, area);
    image->used = frame_->now();

    const uint32_t host_row = way.width * Formats::host_bytes(host);
    read_.resize(size_t(host_row) * way.height);
    bgfx::TextureRegion all;
    all.init(way.handle);
    const uint32_t ready = bgfx::read(all, read_.data());
    while (frame_->flush() < ready) {}                         // the frame that copies, and the ones that bgfx needs until its result is here
    for (int32_t y = 0; y < area.height; ++y) formats_.from_host(desc.format, read_.data() + size_t(y) * host_row, static_cast<uint8_t*>(pixels) + size_t(y) * pitch, uint32_t(area.width));
    return true;
}

}  // namespace nue::legacy::raster::gpu
