#include "nue_legacy/raster/null.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::raster {

void NullDevice::bytes(const void* data, size_t count) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < count; ++i) hash_ = (hash_ ^ p[i]) * 0x100000001B3ull;
}
void NullDevice::area(const Rect& r) { number(uint32_t(r.x)); number(uint32_t(r.y)); number(uint32_t(r.width)); number(uint32_t(r.height)); }

const NullDevice::Kept* NullDevice::find(Texture texture, const char* where) {
    const auto it = textures_.find(texture.id);
    if (it != textures_.end()) return &it->second;
    error(std::string(where) + ": no such texture");
    return nullptr;
}

Texture NullDevice::create_texture(const TextureDesc& desc) {
    if (desc.width == 0 || desc.height == 0 || desc.width > caps_.max_texture_size || desc.height > caps_.max_texture_size || desc.format >= Format::count) {
        error("create_texture: a size or format that no device takes");
        return {};
    }
    number('t'); number(desc.width); number(desc.height); number(desc.levels); number(uint64_t(desc.format)); number(desc.target);
    ++counts_.textures;
    const Texture texture{next_++};
    textures_[texture.id] = Kept{desc, std::vector<uint8_t>(size_t(desc.width) * desc.height * bytes_per_pixel(desc.format))};
    return texture;
}

void NullDevice::update_texture(Texture texture, uint32_t level, Rect r, const void* pixels, uint32_t pitch) {
    if (!find(texture, "update_texture")) return;
    Kept& kept = textures_[texture.id];
    const uint32_t w = std::max(1u, kept.desc.width >> level), h = std::max(1u, kept.desc.height >> level), size = bytes_per_pixel(kept.desc.format);
    if (r.width == 0 || r.height == 0) r = {0, 0, int32_t(w), int32_t(h)};
    if (level >= kept.desc.levels || r.x < 0 || r.y < 0 || r.width < 0 || r.height < 0 || uint32_t(r.x + r.width) > w || uint32_t(r.y + r.height) > h || pitch < uint32_t(r.width) * size) {
        error("update_texture: a rectangle outside the level, or a pitch too small");
        return;
    }
    number('u'); number(texture.id); number(level); area(r);
    ++counts_.updates;
    for (int32_t y = 0; y < r.height; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(pixels) + size_t(y) * pitch;
        bytes(row, size_t(r.width) * size);
        if (level == 0) std::memcpy(kept.pixels.data() + (size_t(r.y + y) * w + size_t(r.x)) * size, row, size_t(r.width) * size);
    }
}

Program NullDevice::create_program(const PixelProgram& program) {
    const std::string wrong = program.check();
    if (!wrong.empty()) { error("create_program " + program.name + ": " + wrong); return {}; }
    if (program.reads_target() && !caps_.read_target) { error("create_program " + program.name + ": reads the target, and this device cannot"); return {}; }
    number('p'); number(program.hash());
    ++counts_.programs;
    const Program made{next_++};
    programs_[made.id] = program;
    return made;
}

void NullDevice::destroy(Texture texture) { number('x'); number(texture.id); if (!textures_.erase(texture.id)) error("destroy: no such texture"); }
void NullDevice::destroy(Program program) { number('y'); number(program.id); if (!programs_.erase(program.id)) error("destroy: no such program"); }

void NullDevice::begin_pass(const PassDesc& pass) {
    if (in_pass_) error("begin_pass inside a pass");
    in_pass_ = true;
    if (pass.color) find(pass.color, "begin_pass");
    if (pass.depth) if (const Kept* depth = find(pass.depth, "begin_pass")) if (depth->desc.format != Format::depth) error("begin_pass: a depth buffer that is not one");
    number('b'); number(pass.color.id); number(pass.depth.id); number(uint64_t(pass.color_load)); number(uint64_t(pass.depth_load)); number(uint64_t(pass.stencil_load));
    if (pass.color_load == Load::clear) bytes(&pass.clear_color, sizeof pass.clear_color);
    if (pass.depth_load == Load::clear) real(pass.clear_depth);
    if (pass.stencil_load == Load::clear) number(pass.clear_stencil);
    ++counts_.passes;
}

void NullDevice::draw(const DrawDesc& d) {
    if (!in_pass_) error("draw outside a pass");
    const auto program = programs_.find(d.program.id);
    if (program == programs_.end()) { error("draw: no such program"); return; }
    const uint8_t samplers = program->second.samplers();
    for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n) if ((samplers >> n & 1) && !d.textures[n]) error("draw: the program reads a texture that is not given");
    if (program->second.constants() > d.constants.size()) error("draw: the program reads more constants than are given");
    for (uint32_t i : d.indices) if (i >= d.vertices.size()) { error("draw: an index beyond the vertices"); break; }

    number('d'); number(d.program.id); number(uint64_t(d.topology));
    number(d.vertices.size()); bytes(d.vertices.data(), d.vertices.size_bytes());
    number(d.indices.size()); bytes(d.indices.data(), d.indices.size_bytes());
    for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n) {
        if (!(samplers >> n & 1)) continue;
        const Sampler& s = d.samplers[n];
        number(d.textures[n].id); number(uint64_t(s.min)); number(uint64_t(s.mag)); number(uint64_t(s.mip)); number(s.mips); number(uint64_t(s.u)); number(uint64_t(s.v));
    }
    number(d.constants.size()); bytes(d.constants.data(), d.constants.size_bytes());
    number(d.blend.enable); number(d.blend.write_mask);
    if (d.blend.enable) {
        number(uint64_t(d.blend.src)); number(uint64_t(d.blend.dst)); number(uint64_t(d.blend.src_alpha)); number(uint64_t(d.blend.dst_alpha)); number(uint64_t(d.blend.op)); number(uint64_t(d.blend.op_alpha));
        bytes(&d.blend.constant, sizeof d.blend.constant);
    }
    number(d.depth.test); number(d.depth.write); number(uint64_t(d.depth.compare)); real(d.depth.bias); number(d.depth.stencil);
    if (d.depth.stencil) {
        number(uint64_t(d.depth.stencil_compare)); number(uint64_t(d.depth.stencil_fail)); number(uint64_t(d.depth.stencil_depth_fail)); number(uint64_t(d.depth.stencil_pass));
        number(d.depth.stencil_reference); number(d.depth.stencil_read_mask); number(d.depth.stencil_write_mask);
    }
    number(uint64_t(d.cull)); area(d.viewport); area(d.scissor);
    ++counts_.draws;
    counts_.vertices += uint32_t(d.vertices.size());

    last_.desc = d;
    last_.vertices.assign(d.vertices.begin(), d.vertices.end());
    last_.indices.assign(d.indices.begin(), d.indices.end());
    last_.constants.assign(d.constants.begin(), d.constants.end());
    last_.desc.vertices = last_.vertices;
    last_.desc.indices = last_.indices;
    last_.desc.constants = last_.constants;
    last_.program = program->second;
}

void NullDevice::end_pass() { if (!in_pass_) error("end_pass outside a pass"); in_pass_ = false; number('e'); }

void NullDevice::copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) {
    if (in_pass_) error("copy inside a pass");
    find(to, "copy");
    find(from, "copy");
    number('c'); number(to.id); area(to_area); number(from.id); area(from_area); number(uint64_t(filter));
    ++counts_.copies;
}

bool NullDevice::read_back(Texture texture, Rect r, void* pixels, uint32_t pitch) {
    const Kept* kept = find(texture, "read_back");
    if (!kept) return false;
    const uint32_t w = kept->desc.width, h = kept->desc.height, size = bytes_per_pixel(kept->desc.format);
    if (r.width == 0 || r.height == 0) r = {0, 0, int32_t(w), int32_t(h)};
    if (r.x < 0 || r.y < 0 || uint32_t(r.x + r.width) > w || uint32_t(r.y + r.height) > h) { error("read_back: a rectangle outside the texture"); return false; }
    number('r'); number(texture.id); area(r);
    ++counts_.read_backs;
    for (int32_t y = 0; y < r.height; ++y)
        std::memcpy(static_cast<uint8_t*>(pixels) + size_t(y) * pitch, kept->pixels.data() + (size_t(r.y + y) * w + size_t(r.x)) * size, size_t(r.width) * size);
    return true;
}

void NullDevice::present(Texture texture, const PresentDesc& desc) {
    if (in_pass_) error("present inside a pass");
    find(texture, "present");
    number('f'); number(texture.id); area(desc.source); real(desc.aspect); number(uint64_t(desc.filter));
    ++counts_.presents;
}

}  // namespace nue::legacy::raster
