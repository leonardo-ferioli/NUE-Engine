// The device itself: what exists, the pass that is open, and what is refused. A call that a graphics card would not take does nothing here either, with one line in the log for each kind of mistake.
#include "nue_legacy/raster/software.hpp"

#include "copy.hpp"
#include "draw.hpp"
#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster {

namespace {

using namespace software;

// An empty rectangle is all of it. False when it does not lie inside.
bool settle(Rect& r, uint32_t width, uint32_t height) {
    if (r.width == 0 || r.height == 0) r = {0, 0, int32_t(width), int32_t(height)};
    return r.x >= 0 && r.y >= 0 && r.width > 0 && r.height > 0 && int64_t(r.x) + r.width <= int64_t(width) && int64_t(r.y) + r.height <= int64_t(height);
}

class SoftwareDevice final : public Device {
public:
    SoftwareDevice(Presented presented, void* user) : presented_(presented), user_(user) {
        caps_.name = "software";
        caps_.read_target = true;
    }

    const Caps& caps() const override { return caps_; }

    Texture create_texture(const TextureDesc& desc) override {
        if (desc.width == 0 || desc.height == 0 || desc.width > caps_.max_texture_size || desc.height > caps_.max_texture_size || desc.format >= Format::count) {
            complain("create_texture: " + std::to_string(desc.width) + " x " + std::to_string(desc.height) + ", format " + std::to_string(unsigned(desc.format)) + ": no such texture can be made");
            return {};
        }
        if (desc.levels == 0 || desc.levels > full_chain(desc.width, desc.height)) {
            complain("create_texture: " + std::to_string(desc.levels) + " levels for " + std::to_string(desc.width) + " x " + std::to_string(desc.height));
            return {};
        }
        const Texture made{next_++};
        surfaces_.emplace(made.id, Surface(desc));
        return made;
    }

    void update_texture(Texture texture, uint32_t level, Rect area, const void* pixels, uint32_t pitch) override {
        Surface* s = find(texture, "update_texture");
        if (!s) return;
        if (level >= s->levels.size() || !settle(area, s->levels[level].width, s->levels[level].height)) return complain("update_texture: outside the texture");
        const size_t row = size_t(area.width) * s->pixel_bytes();
        if (!pixels || (pitch < row && area.height > 1)) return complain("update_texture: rows shorter than the rectangle, or no pixels");
        for (int32_t y = 0; y < area.height; ++y) std::memcpy(s->at(level, uint32_t(area.x), uint32_t(area.y + y)), static_cast<const uint8_t*>(pixels) + size_t(y) * pitch, row);
    }

    Program create_program(const PixelProgram& program) override {
        const std::string wrong = program.check();
        if (!wrong.empty()) {
            complain("create_program: " + program.name + ": " + wrong);
            return {};
        }
        const Program made{next_++};
        programs_.emplace(made.id, Decoded(program));
        return made;
    }

    void destroy(Texture texture) override {
        Surface* s = find(texture, "destroy");
        if (!s) return;
        if (to_.color == s || to_.depth == s) {
            complain("destroy: a texture that the open pass draws to");
            to_ = {};
        }
        surfaces_.erase(texture.id);
    }
    void destroy(Program program) override { if (!programs_.erase(program.id)) complain("destroy: no such program"); }

    void begin_pass(const PassDesc& pass) override {
        if (in_pass_) complain("begin_pass inside a pass");
        in_pass_ = true;
        to_ = {};
        Attachments to;
        if (pass.color && !(to.color = find(pass.color, "begin_pass"))) return;
        if (pass.depth && !(to.depth = find(pass.depth, "begin_pass"))) return;
        const Surface* any = to.color ? to.color : to.depth;
        if (!any) return complain("begin_pass: nothing to draw to");
        if (to.color && (!to.color->desc.target || to.color->desc.format == Format::depth)) return complain("begin_pass: the colour texture was not made to be drawn to (TextureDesc::target)");
        if (to.depth && to.depth->desc.format != Format::depth) return complain("begin_pass: the depth texture is not Format::depth");
        if (to.color && to.depth && (to.color->desc.width != to.depth->desc.width || to.color->desc.height != to.depth->desc.height)) return complain("begin_pass: colour and depth of different sizes");
        to.width = any->desc.width;
        to.height = any->desc.height;
        to_ = to;
        if (to.color) begin_color(*to.color, pass);
        if (to.depth) begin_depth(*to.depth, pass);
    }

    void draw(const DrawDesc& given) override {
        if (!in_pass_) return complain("draw outside a pass");
        if (to_.width == 0) return;                                          // begin_pass said why
        const auto program = programs_.find(given.program.id);
        if (program == programs_.end()) return complain("draw: no such program");
        const Decoded& decoded = program->second;
        DrawDesc desc = given;
        if (desc.viewport.width <= 0 || desc.viewport.height <= 0) desc.viewport = {0, 0, int32_t(to_.width), int32_t(to_.height)};
        const int64_t far_side = View::kFarthest;
        if (desc.viewport.x < -far_side || desc.viewport.y < -far_side || int64_t(desc.viewport.x) + desc.viewport.width > far_side || int64_t(desc.viewport.y) + desc.viewport.height > far_side)
            return complain("draw: a viewport more than " + std::to_string(far_side) + " pixels away");
        const Surface* textures[PixelProgram::kMaxSamplers] = {};
        for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n) {
            if (!(decoded.textures >> n & 1)) continue;
            const Surface* s = find(desc.textures[n], "draw");               // without one the program reads zeros
            if (s && s->desc.format == Format::depth) complain("draw: a depth buffer as a texture; it reads as zeros");
            else textures[n] = s;
            if (s && (s == to_.color || s == to_.depth)) complain("draw: a texture that the pass draws to. Here it reads as it is at each pixel, and on a graphics card nobody knows");
        }
        if (decoded.constants > desc.constants.size()) complain("draw: the program reads more constants than are given; the others are 0");
        if (!Draw(desc, decoded, textures, to_, runner_).run()) complain("draw: an index beyond the vertices");
    }

    void end_pass() override {
        if (!in_pass_) complain("end_pass outside a pass");
        in_pass_ = false;
        to_ = {};
    }

    void copy(Texture to, Rect to_area, Texture from, Rect from_area, Filter filter) override {
        if (in_pass_) return complain("copy inside a pass");
        Surface* target = find(to, "copy");
        const Surface* source = find(from, "copy");
        if (!target || !source) return;
        if (!settle(to_area, target->desc.width, target->desc.height) || !settle(from_area, source->desc.width, source->desc.height)) return complain("copy: a rectangle outside its texture");
        if ((target->desc.format == Format::depth) != (source->desc.format == Format::depth)) return complain("copy: between colour and depth");
        copy_area(*target, to_area, *source, from_area, filter);
    }

    bool read_back(Texture texture, Rect area, void* pixels, uint32_t pitch) override {
        if (in_pass_) { complain("read_back inside a pass"); return false; }
        const Surface* s = find(texture, "read_back");
        if (!s) return false;
        if (!settle(area, s->desc.width, s->desc.height)) { complain("read_back: a rectangle outside the texture"); return false; }
        const size_t row = size_t(area.width) * s->pixel_bytes();
        if (!pixels || (pitch < row && area.height > 1)) { complain("read_back: rows shorter than the rectangle, or nowhere to write"); return false; }
        for (int32_t y = 0; y < area.height; ++y) std::memcpy(static_cast<uint8_t*>(pixels) + size_t(y) * pitch, s->at(0, uint32_t(area.x), uint32_t(area.y + y)), row);
        return true;
    }

    void present(Texture texture, const PresentDesc& desc) override {
        if (in_pass_) return complain("present inside a pass");
        const Surface* s = find(texture, "present");
        if (!s) return;
        Rect area = desc.source;
        if (s->desc.format == Format::depth || !settle(area, s->desc.width, s->desc.height)) return complain("present: a depth buffer, or a rectangle outside the texture");
        if (!presented_) return;
        std::vector<uint8_t> shown(size_t(area.width) * size_t(area.height) * 4);
        uint8_t* p = shown.data();
        for (int32_t y = 0; y < area.height; ++y) {
            for (int32_t x = 0; x < area.width; ++x, p += 4) {
                const Four color = s->load(0, uint32_t(area.x + x), uint32_t(area.y + y));
                for (unsigned c = 0; c < 4; ++c) p[c] = uint8_t(to_steps(color[c], 255));
            }
        }
        presented_(user_, uint32_t(area.width), uint32_t(area.height), shown.data());
    }

private:
    void complain(const std::string& text) {
        if (said_.insert(text).second) nue_log_write(NUE_LOG_WARN, "raster", nullptr, 0, "software device: %s", text.c_str());
    }

    Surface* find(Texture texture, const char* where) {
        const auto it = surfaces_.find(texture.id);
        if (it != surfaces_.end()) return &it->second;
        complain(std::string(where) + (texture ? ": a texture that does not exist" : ": no texture given"));
        return nullptr;
    }

    static void begin_color(Surface& s, const PassDesc& pass) {
        if (pass.color_load == Load::discard) std::fill(s.bytes.begin(), s.bytes.end(), kUnwritten);
        if (pass.color_load != Load::clear) return;
        const Four color{pass.clear_color.x, pass.clear_color.y, pass.clear_color.z, pass.clear_color.w};
        for (uint32_t y = 0; y < s.desc.height; ++y) for (uint32_t x = 0; x < s.desc.width; ++x) s.store(x, y, color);
    }

    static void begin_depth(Surface& s, const PassDesc& pass) {
        if (pass.depth_load == Load::keep && pass.stencil_load == Load::keep) return;
        const uint32_t unwritten = kUnwritten * 0x01010101u;
        uint32_t keep = 0, now = 0;
        if (pass.depth_load == Load::keep) keep |= kDepthTop;
        else now |= (pass.depth_load == Load::clear ? to_steps(pass.clear_depth, kDepthTop) : unwritten) & kDepthTop;
        if (pass.stencil_load == Load::keep) keep |= ~kDepthTop;
        else now |= (pass.stencil_load == Load::clear ? uint32_t(pass.clear_stencil) << 24 : unwritten) & ~kDepthTop;
        for (uint32_t y = 0; y < s.desc.height; ++y) for (uint32_t x = 0; x < s.desc.width; ++x) s.set_depth_word(x, y, (s.depth_word(x, y) & keep) | now);
    }

    Caps caps_;
    Presented presented_;
    void* user_;
    std::unordered_map<uint32_t, Surface> surfaces_;                         // their places stay where they are while others come and go
    std::unordered_map<uint32_t, Decoded> programs_;
    uint32_t next_ = 1;
    bool in_pass_ = false;
    Attachments to_;
    Runner runner_;
    std::set<std::string> said_;
};

}  // namespace

std::unique_ptr<Device> create_software_device(Presented presented, void* user) { return std::make_unique<SoftwareDevice>(presented, user); }

}  // namespace nue::legacy::raster
