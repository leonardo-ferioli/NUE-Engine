// Depth and stencil as numbers in a colour texture. A program can read the depth of a buffer but not its stencil, and write a depth but no stencil; the stencil goes bit by bit, with the stencil test.
#include "bgfx_device.hpp"

#include <array>

namespace nue::legacy::raster::gpu {

namespace {

Float4 numbers(const Rect& r) { return {float(r.x), float(r.y), float(r.width), float(r.height)}; }
constexpr bgfx::TextureHandle kNone = BGFX_INVALID_HANDLE;

}  // namespace

Textures::Scratch BgfxDevice::words_of(Image& depth, const Rect& area) {
    const uint32_t width = depth.desc.width, height = depth.desc.height;
    // As large as the depth buffer: the two are drawn to together.
    const Textures::Scratch words = textures_->scratch(Purpose::target, bgfx::TextureFormat::RGBA8, width, height, frame_->now(), true);
    if (!bgfx::isValid(words.handle)) {
        complain("copy of a depth buffer: bgfx has no room for another texture");
        return words;
    }
    Fill f;
    f.program = own(Own::depth_to_words);
    f.area = area;
    f.source = all_of(depth.handle, width, height);
    fill({{textures_->buffer(words.handle, kNone), width, height}}, f);

    // Alpha is 0 now. Each bit is added where the test finds it.
    Place both;
    both.target = {textures_->buffer(words.handle, depth.handle), width, height};
    both.depth = true;
    f.program = own(Own::constant);
    f.source = {};
    f.blend.enable = true;
    f.blend.src = f.blend.dst = f.blend.src_alpha = f.blend.dst_alpha = BlendFactor::one;
    f.blend.write_mask = 8;
    f.depth.stencil = true;
    f.depth.stencil_compare = Compare::equal;
    f.depth.stencil_write_mask = 0;
    for (uint32_t bit = 1; bit < 256; bit <<= 1) {
        f.constants[0] = {0, 0, 0, float(bit) / 255.0f};
        f.depth.stencil_reference = f.depth.stencil_read_mask = uint8_t(bit);
        fill(both, f);
    }
    return words;
}

void BgfxDevice::depth_from_words(Image& depth, const Rect& area, const Bound& words, const Rect& from) {
    Place to;
    to.target = {textures_->buffer(kNone, depth.handle), depth.desc.width, depth.desc.height};
    to.color = false;
    to.depth = true;
    Fill f;
    f.program = own(Own::words_to_depth);
    f.area = area;
    f.source = words;
    f.constants[0] = numbers(area);
    f.constants[1] = numbers(from);
    f.depth.write = true;
    f.depth.stencil = true;
    f.depth.stencil_pass = StencilOp::zero;
    fill(to, f);

    f.program = own(Own::words_to_stencil);
    f.depth.write = false;
    f.depth.stencil_pass = StencilOp::replace;
    f.depth.stencil_reference = 0xFF;
    for (uint32_t bit = 1; bit < 256; bit <<= 1) {
        f.constants[2] = {float(bit), float(bit), float(bit), float(bit)};
        f.depth.stencil_write_mask = uint8_t(bit);
        fill(to, f);
    }
}

// A renderer that multiplies 24 bits by a rounded 1 / 0xFFFFFF where it should divide gives a program the same number for two neighbours (0xFFFFFE and 0xFFFFFF are both 1 on Mesa's CPU renderer), and what
// is lost there no program finds again. It happens to about a third of all words, so a few of them tell.
bool BgfxDevice::keeps_depth_words() {
    constexpr uint32_t kSide = 16;
    std::array<uint32_t, kSide * kSide> words, back{};
    for (uint32_t n = 0; n < words.size(); ++n) words[n] = n < 4 ? 0x00FFFFFF - n : n * 0x9E3779B1u;
    if (!formats_.drawable(Format::depth)) return true;        // there are none
    const Texture t = create_texture({kSide, kSide, 1, Format::depth, false});
    if (!t) return true;
    update_texture(t, 0, {}, words.data(), kSide * 4);
    const bool read = read_back(t, {}, back.data(), kSide * 4);
    destroy(t);
    return read && back == words;
}

}  // namespace nue::legacy::raster::gpu
