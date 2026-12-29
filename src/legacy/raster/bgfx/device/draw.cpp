// A draw: what the layer says as the calls that bgfx wants, in the view that the frame gives for it.
#include "bgfx_device.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::raster::gpu {

void BgfxDevice::draw(const DrawDesc& given) {
    if (!pass_.open) return complain("draw outside a pass");
    if (!pass_.usable) return;                                 // begin_pass said why
    const Programs::Facts* program = programs_->find(given.program.id);
    if (!program) return complain("draw: no such program");
    const Rect& v = given.viewport;
    constexpr int64_t kFarthest = 32768;                       // what every graphics card takes; the CPU device refuses the same
    if (v.width > 0 && v.height > 0 && (v.x < -kFarthest || v.y < -kFarthest || int64_t(v.x) + v.width > kFarthest || int64_t(v.y) + v.height > kFarthest))
        return complain("draw: a viewport more than " + std::to_string(kFarthest) + " pixels away");
    if (program->constants > given.constants.size()) complain("draw: the program reads more constants than are given; the others are 0");

    begin_operation();
    Reads reads;
    for (uint32_t n = 0; n < PixelProgram::kMaxSamplers; ++n) {
        if (!(program->textures >> n & 1)) continue;
        Image* image = find(given.textures[n], "draw");        // without one the program reads zeros
        if (!image) continue;
        if (given.textures[n].id == pass_.color || given.textures[n].id == pass_.depth) complain("draw: a texture that the pass draws to. The program reads it as it was before this draw, and only level 0");
        if (image->desc.format == Format::depth) {
            complain("draw: a depth buffer as a texture; it reads as zeros");
            continue;
        }
        const Sampler& s = given.samplers[n];
        reads.textures[n] = {image->handle, sampler_flags(s), s.mips, float(image->desc.width), float(image->desc.height), float(image->desc.levels)};
        if (given.textures[n].id == pass_.color) reads.copied[n] = image;
    }
    if (program->target) {
        reads.copied[spirv::kTargetStage] = textures_->find(pass_.color);
        if (!reads.copied[spirv::kTargetStage]) complain("draw: the program reads the target, and the pass has no colour; it reads as zeros");
    }

    const Primitives primitives = usable(given.topology, given.vertices, given.indices, indices_);
    if (primitives.beyond) complain("draw: an index beyond the vertices");
    submit(pass_.place, given, primitives, given.program.id, reads);

    const uint32_t now = frame_->now();
    for (uint32_t id : {pass_.color, pass_.depth}) if (Image* image = textures_->find(id)) image->used = now;
    for (uint32_t n = 0; n < PixelProgram::kMaxSamplers; ++n) if (program->textures >> n & 1) if (Image* image = textures_->find(given.textures[n].id)) image->used = now;
}

ClipSpace BgfxDevice::clip_space(const Place& to) const {
    const bgfx::Caps& caps = frame_->caps();
    return {caps.homogeneousDepth, caps.originBottomLeft && !to.window};
}

bool BgfxDevice::submit(const Place& to, const DrawDesc& desc, const Primitives& primitives, uint32_t program, Reads& reads) {
    const float bias = desc.depth.bias;
    const bool in_pixels = bias != 0 && !bias_fits(desc.vertices, bias);
    const ClipSpace clip = clip_space(to);
    const Placement placement = place(desc.viewport, desc.scissor, to.target.width, to.target.height, clip, in_pixels ? 0 : bias);
    if (placement.empty || primitives.count == 0) return true;

    bool full = false;
    std::string error;
    Programs::Ready ready = programs_->ready(program, in_pixels, full, error);
    if (full) {                                                // the ones that made way are gone when the frame is over
        frame_->flush();
        frame_->flush();
        ready = programs_->ready(program, in_pixels, full, error);
    }
    if (!bgfx::isValid(ready.handle)) {
        if (!error.empty()) complain("draw: " + error);
        return false;
    }

    const uint32_t vertices = primitives.indices.empty() ? primitives.count : uint32_t(desc.vertices.size()), indices = uint32_t(primitives.indices.size());
    const uint16_t stages = ready.module->stages();
    uint32_t copies = 0;
    for (uint32_t n = 0; n < spirv::kStages; ++n) if ((stages >> n & 1) && reads.copied[n]) ++copies;
    if (!frame_->make_room(1, copies, vertices, indices, &layout_)) {
        complain("draw: more vertices than bgfx takes at once");
        return false;
    }
    const Rect all{0, 0, int32_t(to.target.width), int32_t(to.target.height)}, viewport = desc.viewport.width > 0 && desc.viewport.height > 0 ? desc.viewport : all;
    for (uint32_t n = 0; n < spirv::kStages; ++n) {
        Image* image = stages >> n & 1 ? reads.copied[n] : nullptr;
        if (!image) continue;
        // Program::target needs the pixels that this draw touches, and a texture all of them.
        const Rect area = n == spirv::kTargetStage ? touched(desc.vertices, viewport, placement.area) : Rect{0, 0, int32_t(image->desc.width), int32_t(image->desc.height)};
        const Textures::Scratch copy = textures_->scratch(Purpose::copy, formats_.of(image->desc.format), image->desc.width, image->desc.height, frame_->now(), true);
        if (area.width > 0 && bgfx::isValid(copy.handle)) blit(to.target, copy.handle, 0, area.x, area.y, image->handle, area);
        Bound& b = reads.textures[n];
        const uint32_t flags = n == spirv::kTargetStage ? BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_POINT : b.flags;
        b = all_of(copy.handle, image->desc.width, image->desc.height);
        b.flags = flags;
    }

    bgfx::TransientVertexBuffer vertex_buffer;
    bgfx::allocTransientVertexBuffer(&vertex_buffer, vertices, layout_);
    std::memcpy(vertex_buffer.data, desc.vertices.data(), size_t(vertices) * sizeof(Vertex));
    if (desc.topology == Topology::points) centre_points(reinterpret_cast<Vertex*>(vertex_buffer.data), vertices, viewport);
    bgfx::setVertexBuffer(0, &vertex_buffer);
    if (indices) {
        bgfx::TransientIndexBuffer index_buffer;
        bgfx::allocTransientIndexBuffer(&index_buffer, indices, true);
        std::memcpy(index_buffer.data, primitives.indices.data(), size_t(indices) * 4);
        bgfx::setIndexBuffer(&index_buffer);
    }

    // The block of the pixel stage: constants, sizes, bias (spirv/pixel.hpp).
    const spirv::PixelModule& module = *ready.module;
    block_.assign(module.vectors(), Float4{});
    std::copy_n(desc.constants.begin(), std::min<size_t>(desc.constants.size(), module.constants), block_.begin());
    size_t at = module.constants;
    for (uint32_t n = 0; n < PixelProgram::kMaxSamplers; ++n) if (module.sized >> n & 1) block_[at++] = {reads.textures[n].width, reads.textures[n].height, reads.textures[n].levels, 0};
    if (module.bias) block_[module.bias_at()].x = bias;
    bgfx::setUniform(programs_->vertex_block(), placement.vectors, spirv::kVertexVectors);
    if (!block_.empty()) bgfx::setUniform(programs_->pixel_block(), block_.data(), uint16_t(block_.size()));

    for (uint32_t n = 0; n < spirv::kStages; ++n) {
        if (!(stages >> n & 1)) continue;
        const Bound& b = reads.textures[n];
        const uint8_t stage = uint8_t(n);
        if (!bgfx::isValid(b.handle)) bgfx::setTexture(stage, programs_->texture(n), textures_->zeros(), BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_POINT);
        else if (b.mips || b.levels <= 1) bgfx::setTexture(stage, programs_->texture(n), b.handle, b.flags);
        else bgfx::setTexture(stage, programs_->texture(n), b.handle, 0, 1, 0, uint8_t(b.levels), b.flags, 0, 1);          // a quarter of a level at most: level 0, and still smaller or larger than life
        if (bgfx::isValid(programs_->fetched(n))) {
            const uint32_t same = n;
            bgfx::setUniform(programs_->fetched(n), &same);
        }
    }

    const State state = state_of(desc, to.color, to.depth, clip.upside_down);
    bgfx::setState(state.bits, state.constant);
    if (state.stencil != BGFX_STENCIL_NONE) bgfx::setStencil(state.stencil, state.stencil_write);
    const Rect& s = placement.scissor;
    if (s.width != all.width || s.height != all.height) bgfx::setScissor(uint16_t(s.x), uint16_t(s.y), uint16_t(s.width), uint16_t(s.height));
    bgfx::submit(frame_->draws(to.target), ready.handle);
    return true;
}

bool BgfxDevice::fill(const Place& to, const Fill& f) {
    // One triangle over the whole area: two would meet on a line, where a pixel could be drawn twice.
    Vertex corners[3];
    corners[0].x = -1, corners[0].y = 1;
    corners[1].x = 3, corners[1].y = 1, corners[1].s = 2;
    corners[2].x = -1, corners[2].y = -3, corners[2].t = 2;
    DrawDesc d;
    d.vertices = corners;
    d.constants = f.constants;
    d.blend = f.blend;
    d.depth = f.depth;
    d.viewport = f.area;
    Reads reads;
    reads.textures[0] = f.source;
    Primitives primitives;
    primitives.count = 3;
    return f.program != 0 && submit(to, d, primitives, f.program, reads);
}

uint32_t BgfxDevice::own(Own which) {
    uint32_t& id = own_[unsigned(which)];
    if (id) return id;
    const PixelProgram program = own_program(which);
    std::string error;
    id = programs_->add(program, error);
    if (!id) complain("the device's own program \"" + program.name + "\": " + error);
    return id;
}

void BgfxDevice::blit(const Target& next, bgfx::TextureHandle to, uint32_t to_level, int32_t x, int32_t y, bgfx::TextureHandle from, const Rect& area) {
    bgfx::TextureRegion target, source;
    target.init(to, uint16_t(x), uint16_t(y), uint16_t(area.width), uint16_t(area.height));
    target.mip = uint8_t(to_level);
    source.init(from, uint16_t(area.x), uint16_t(area.y), uint16_t(area.width), uint16_t(area.height));
    bgfx::blit(frame_->copies(next), target, source);
}

}  // namespace nue::legacy::raster::gpu
