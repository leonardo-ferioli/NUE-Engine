// From one texture to another: as it is when nothing changes, and drawn when the size or the format does. And from a texture to the window.
#include "bgfx_device.hpp"

namespace nue::legacy::raster::gpu {

namespace {

Float4 numbers(const Rect& r) { return {float(r.x), float(r.y), float(r.width), float(r.height)}; }
constexpr bgfx::TextureHandle kNone = BGFX_INVALID_HANDLE;

}  // namespace

void BgfxDevice::copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) {
    if (pass_.open) return complain("copy inside a pass");
    Image *target = find(to, "copy"), *source = find(from, "copy");
    if (!target || !source) return;
    const TextureDesc &a = target->desc, &b = source->desc;
    if (!settle(to_area, a.width, a.height) || !settle(from_area, b.width, b.height)) return complain("copy: a rectangle outside its texture");
    if ((a.format == Format::depth) != (b.format == Format::depth)) return complain("copy: between colour and depth");
    begin_operation();
    const bool same_size = to_area.width == from_area.width && to_area.height == from_area.height;
    if (a.format == Format::depth) {
        const bool whole = target != source && a.width == b.width && a.height == b.height && same_size && uint32_t(to_area.width) == a.width && uint32_t(to_area.height) == a.height;
        if (whole) {
            copy_same(*target, to_area, *source, from_area);
        } else {
            const Textures::Scratch words = words_of(*source, from_area);
            if (bgfx::isValid(words.handle)) depth_from_words(*target, to_area, all_of(words.handle, words.width, words.height), from_area);
        }
    } else if (same_size && a.format == b.format) {
        copy_same(*target, to_area, *source, from_area);
    } else {
        copy_stretched(*target, to_area, *source, from_area, same_size ? Filter::point : filter);
    }
    target->used = source->used = frame_->now();
}

void BgfxDevice::copy_same(Image& to, const Rect& to_area, Image& from, const Rect& from_area) {
    frame_->make_room(0, 2);
    if (&to != &from) return blit(Target{}, to.handle, 0, to_area.x, to_area.y, from.handle, from_area);
    // Within one texture the two may overlap, and not every renderer copies a texture to itself at all.
    const Textures::Scratch way = textures_->scratch(Purpose::copy, formats_.of(from.desc.format), uint32_t(from_area.width), uint32_t(from_area.height), frame_->now());
    if (!bgfx::isValid(way.handle)) return complain("copy: bgfx has no room for another texture");
    blit(Target{}, way.handle, 0, 0, 0, from.handle, from_area);
    blit(Target{}, to.handle, 0, to_area.x, to_area.y, way.handle, {0, 0, from_area.width, from_area.height});
}

void BgfxDevice::copy_stretched(Image& to, const Rect& to_area, Image& from, const Rect& from_area, Filter filter) {
    Fill f;
    f.program = own(filter == Filter::linear ? Own::copy_linear : Own::copy_point);
    f.source = all_of(from.handle, from.desc.width, from.desc.height);
    f.constants[1] = numbers(from_area);
    if (&to == &from) {
        frame_->make_room(0, 1);
        const Textures::Scratch way = textures_->scratch(Purpose::copy, formats_.of(from.desc.format), uint32_t(from_area.width), uint32_t(from_area.height), frame_->now());
        if (!bgfx::isValid(way.handle)) return complain("copy: bgfx has no room for another texture");
        blit(Target{}, way.handle, 0, 0, 0, from.handle, from_area);
        f.source = all_of(way.handle, way.width, way.height);
        f.constants[1] = numbers({0, 0, from_area.width, from_area.height});
    }
    if (to.desc.target) {
        f.area = to_area;
        f.constants[0] = numbers(to_area);
        fill({{textures_->buffer(to.handle, kNone), to.desc.width, to.desc.height}}, f);
        return;
    }
    if (!formats_.drawable(to.desc.format)) return complain("copy: the renderer cannot draw to format " + std::to_string(unsigned(to.desc.format)));
    const Textures::Scratch way = textures_->scratch(Purpose::target, formats_.of(to.desc.format), uint32_t(to_area.width), uint32_t(to_area.height), frame_->now());
    if (!bgfx::isValid(way.handle)) return complain("copy: bgfx has no room for another texture");
    f.area = {0, 0, to_area.width, to_area.height};
    f.constants[0] = numbers(f.area);
    fill({{textures_->buffer(way.handle, kNone), way.width, way.height}}, f);
    frame_->make_room(0, 1);
    blit(Target{}, to.handle, 0, to_area.x, to_area.y, way.handle, f.area);
}

void BgfxDevice::present(Texture texture, const PresentDesc& desc) {
    if (pass_.open) return complain("present inside a pass");
    Image* image = find(texture, "present");
    if (!image) return;
    Rect area = desc.source;
    if (image->desc.format == Format::depth || !settle(area, image->desc.width, image->desc.height)) return complain("present: a depth buffer, or a rectangle outside the texture");
    if (frame_->has_window() && frame_->width() != 0 && frame_->height() != 0) {
        begin_operation();
        Place window;
        window.target.width = frame_->width();                 // and no frame buffer: that is the window
        window.target.height = frame_->height();
        window.window = true;
        frame_->make_room(1, 0);
        frame_->clears(window.target, {BGFX_CLEAR_COLOR, 0x000000FF});      // the bars beside the picture
        Sampler sampler;
        sampler.min = sampler.mag = desc.filter;
        sampler.u = sampler.v = Wrap::clamp;
        Fill f;
        f.program = own(Own::present);
        f.area = letterbox(frame_->width(), frame_->height(), desc.aspect > 0 ? desc.aspect : float(area.width) / float(area.height));
        f.source = {image->handle, sampler_flags(sampler), false, float(image->desc.width), float(image->desc.height), float(image->desc.levels)};
        f.constants[0] = {1.0f / float(image->desc.width), 1.0f / float(image->desc.height), 1, 1};
        f.constants[1] = numbers(area);
        fill(window, f);
        image->used = frame_->now();
    }
    frame_->finish();
}

}  // namespace nue::legacy::raster::gpu
