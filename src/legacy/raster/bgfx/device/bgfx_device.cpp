// What exists, and the pass that is open. What is refused is what the CPU device refuses (raster/software), with one line in the log for each kind of mistake.
#include "bgfx_device.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace nue::legacy::raster::gpu {

namespace {

bool target_of(bgfx::RendererType::Enum renderer, shader::Target& target) {
    switch (renderer) {
        case bgfx::RendererType::Vulkan: case bgfx::RendererType::Noop: target = shader::Target::spirv; return true;
        case bgfx::RendererType::Direct3D11: case bgfx::RendererType::Direct3D12: target = shader::Target::dxbc; return true;
        case bgfx::RendererType::OpenGL: target = shader::Target::glsl; return true;
        case bgfx::RendererType::OpenGLES: target = shader::Target::glsl_es; return true;
        case bgfx::RendererType::Metal: target = shader::Target::msl; return true;
        default: return false;
    }
}

uint32_t full_chain(uint32_t width, uint32_t height) {
    uint32_t levels = 1;
    for (uint32_t size = std::max(width, height); size > 1; size >>= 1) ++levels;
    return levels;
}

// Whether a number is n / 255: then the clear of a view, which has 8 bits, gives exactly that.
bool in_eight_bits(float v) { return v >= 0 && v <= 1 && float(std::floor(v * 255.0f + 0.5f)) / 255.0f == v; }
uint32_t eight_bits(float v) { return !(v > 0) ? 0u : v >= 1 ? 255u : uint32_t(double(v) * 255 + 0.5); }

}  // namespace

std::unique_ptr<BgfxDevice> BgfxDevice::start(const BgfxOptions& options, std::string& error) {
    std::unique_ptr<BgfxDevice> d(new BgfxDevice);
    d->frame_ = Frame::start(options, error);
    if (!d->frame_) return nullptr;
    const bgfx::Caps& caps = d->frame_->caps();
    if (d->frame_->draws_nothing() && !(options.renderer && std::string(options.renderer) == "noop")) return error = "there is no graphics card that bgfx can use", nullptr;
    shader::Target target;
    if (!target_of(caps.rendererType, target)) return error = std::string("no shaders for ") + bgfx::getRendererName(caps.rendererType), nullptr;

    std::string remarks;
    d->formats_.choose(caps, remarks);
    d->textures_ = std::make_unique<Textures>(d->formats_);
    d->programs_ = std::make_unique<Programs>();
    if (!d->programs_->start(target, options.program_limit, error)) return nullptr;
    d->layout_.begin().add(bgfx::Attrib::Position, 4, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true).end();
    static_assert(offsetof(Vertex, s) == 16 && offsetof(Vertex, s1) == 32 && offsetof(Vertex, color0) == 48 && offsetof(Vertex, color1) == 52);

    d->scratch_limit_ = options.scratch_limit;
    d->name_ = std::string("bgfx, ") + bgfx::getRendererName(caps.rendererType);
    d->caps_.name = d->name_.c_str();
    d->caps_.max_texture_size = std::min<uint32_t>(caps.limits.maxTextureSize, 32768);
    d->caps_.read_target = options.read_target;
    if (!d->frame_->draws_nothing() && !d->keeps_depth_words()) {
        const bool better = d->formats_.widen(Format::depth) && d->keeps_depth_words();
        remarks += better ? "depth is kept as a float: the 24 bits of this renderer do not come back as they went in\n" : "the words of a depth buffer do not come back exactly as they went in\n";
    }
    for (size_t at = 0; at < remarks.size();) {
        const size_t end = remarks.find('\n', at);
        d->complain(remarks.substr(at, end - at));
        at = end + 1;
    }
    return d;
}

BgfxDevice::~BgfxDevice() {
    programs_.reset();
    textures_.reset();
}

void BgfxDevice::complain(const std::string& text) {
    if (said_.insert(text).second) nue_log_write(NUE_LOG_WARN, "raster", nullptr, 0, "%s: %s", name_.c_str(), text.c_str());
}

Image* BgfxDevice::find(Texture texture, const char* where) {
    if (Image* image = textures_->find(texture.id)) return image;
    complain(std::string(where) + (texture ? ": a texture that does not exist" : ": no texture given"));
    return nullptr;
}

bool BgfxDevice::settle(Rect& r, uint32_t width, uint32_t height) {
    if (r.width == 0 || r.height == 0) r = {0, 0, int32_t(width), int32_t(height)};
    return r.x >= 0 && r.y >= 0 && r.width > 0 && r.height > 0 && int64_t(r.x) + r.width <= int64_t(width) && int64_t(r.y) + r.height <= int64_t(height);
}

Texture BgfxDevice::create_texture(const TextureDesc& desc) {
    const std::string size = std::to_string(desc.width) + " x " + std::to_string(desc.height);
    if (desc.width == 0 || desc.height == 0 || desc.width > caps_.max_texture_size || desc.height > caps_.max_texture_size || desc.format >= Format::count) {
        complain("create_texture: " + size + ", format " + std::to_string(unsigned(desc.format)) + ": no such texture can be made");
        return {};
    }
    if (desc.levels == 0 || desc.levels > full_chain(desc.width, desc.height)) {
        complain("create_texture: " + std::to_string(desc.levels) + " levels for " + size);
        return {};
    }
    if ((desc.target || desc.format == Format::depth) && !formats_.drawable(desc.format)) {
        complain("create_texture: the renderer cannot draw to format " + std::to_string(unsigned(desc.format)));
        return {};
    }
    uint32_t id = textures_->create(desc);
    if (!id) {                                                 // what was destroyed gives its place back when the frame is over
        frame_->flush();
        frame_->flush();
        id = textures_->create(desc);
    }
    if (!id) complain("create_texture: bgfx has no room for another texture");
    return Texture{id};
}

void BgfxDevice::destroy(Texture texture) {
    if (!find(texture, "destroy")) return;
    if (pass_.open && (pass_.color == texture.id || pass_.depth == texture.id)) {
        complain("destroy: a texture that the open pass draws to");
        pass_.usable = false;
    }
    textures_->destroy(texture.id);
}

Program BgfxDevice::create_program(const PixelProgram& program) {
    std::string error = program.check();
    const uint32_t id = error.empty() ? programs_->add(program, error) : 0;
    if (!id) complain("create_program: " + program.name + ": " + error);
    return Program{id};
}

void BgfxDevice::destroy(Program program) {
    if (!programs_->remove(program.id)) complain("destroy: no such program");
}

void BgfxDevice::begin_pass(const PassDesc& pass) {
    if (pass_.open) complain("begin_pass inside a pass");
    pass_ = {};
    pass_.open = true;
    Image *color = nullptr, *depth = nullptr;
    if (pass.color && !(color = find(pass.color, "begin_pass"))) return;
    if (pass.depth && !(depth = find(pass.depth, "begin_pass"))) return;
    const Image* any = color ? color : depth;
    if (!any) return complain("begin_pass: nothing to draw to");
    if (color && (!color->desc.target || color->desc.format == Format::depth)) return complain("begin_pass: the colour texture was not made to be drawn to (TextureDesc::target)");
    if (depth && depth->desc.format != Format::depth) return complain("begin_pass: the depth texture is not Format::depth");
    if (color && depth && (color->desc.width != depth->desc.width || color->desc.height != depth->desc.height)) return complain("begin_pass: colour and depth of different sizes");
    begin_operation();
    const bgfx::TextureHandle none = BGFX_INVALID_HANDLE;
    pass_.place.target = {textures_->buffer(color ? color->handle : none, depth ? depth->handle : none), any->desc.width, any->desc.height};
    if (!bgfx::isValid(pass_.place.target.buffer)) return complain("begin_pass: bgfx makes no frame buffer of these");
    pass_.place.color = color != nullptr;
    pass_.place.depth = depth != nullptr;
    pass_.color = pass.color.id;
    pass_.depth = pass.depth.id;
    pass_.usable = true;
    clear(pass);
}

// `discard` leaves things as they are: the promise is only that nobody looks.
void BgfxDevice::clear(const PassDesc& pass) {
    Clear c;
    bool by_hand = false;
    const Float4& color = pass.clear_color;
    if (pass_.place.color && pass.color_load == Load::clear) {
        const Format format = textures_->find(pass.color.id)->desc.format;
        by_hand = format != Format::rgba8 && format != Format::r8 && !(in_eight_bits(color.x) && in_eight_bits(color.y) && in_eight_bits(color.z) && in_eight_bits(color.w));
        if (!by_hand) c.what |= BGFX_CLEAR_COLOR;
        c.color = eight_bits(color.x) << 24 | eight_bits(color.y) << 16 | eight_bits(color.z) << 8 | eight_bits(color.w);
    }
    if (pass_.place.depth && pass.depth_load == Load::clear) {
        c.what |= BGFX_CLEAR_DEPTH;
        c.depth = pass.clear_depth > 0 ? std::min(pass.clear_depth, 1.0f) : 0.0f;
    }
    if (pass_.place.depth && pass.stencil_load == Load::clear) {
        c.what |= BGFX_CLEAR_STENCIL;
        c.stencil = pass.clear_stencil;
    }
    if (c.what) {
        frame_->make_room(1, 0);
        frame_->clears(pass_.place.target, c);
    }
    if (by_hand) {                                             // more than 8 bits, or more than 1
        Fill f;
        f.program = own(Own::constant);
        f.constants[0] = color;
        fill(pass_.place, f);
    }
    for (uint32_t id : {pass_.color, pass_.depth}) if (Image* image = textures_->find(id)) image->used = frame_->now();
}

void BgfxDevice::end_pass() {
    if (!pass_.open) complain("end_pass outside a pass");
    pass_ = {};
}

}  // namespace nue::legacy::raster::gpu
