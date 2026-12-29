// What the device calculates before a graphics card sees anything: states, places, formats. The expected numbers are bgfx's own names, and the definitions of raster/types.hpp and raster/device.hpp worked out
// by hand or with fractions. And the whole device over bgfx's renderer that draws nothing, which every machine has: what it takes, and what it refuses.
#include "device/formats.hpp"
#include "device/geometry.hpp"
#include "device/state.hpp"
#include "nue_legacy/raster/bgfx/device.hpp"
#include "nue_legacy/raster/software.hpp"
#include "programs.hpp"

#include "nue_test.h"

#include <cmath>
#include <cstring>
#include <limits>

using namespace raster_test;
using namespace nue::legacy::raster::gpu;

namespace {

Vertex corner(float x, float y, float z = 0.5f, float w = 1) {
    Vertex v;
    v.x = x, v.y = y, v.z = z, v.w = w;
    return v;
}
bool same(const Rect& r, int x, int y, int width, int height) { return r == Rect{x, y, width, height}; }

}  // namespace

TEST_CASE(states) {
    DrawDesc d;
    const State plain = state_of(d, true, true, false);
    CHECK(plain.bits == (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A));
    CHECK(plain.stencil == BGFX_STENCIL_NONE);

    d.blend.enable = true;
    d.blend.src = BlendFactor::src_alpha;
    d.blend.dst = BlendFactor::inv_src_alpha;
    d.blend.src_alpha = BlendFactor::constant;
    d.blend.dst_alpha = BlendFactor::inv_dst_color;            // of an alpha: the alpha
    d.blend.op = BlendOp::reverse_subtract;
    d.blend.op_alpha = BlendOp::max;
    d.blend.write_mask = 5;
    d.blend.constant = {1, 0.5f, 0, 0.25f};
    const State blended = state_of(d, true, true, false);
    CHECK(blended.bits == (BGFX_STATE_WRITE_R | BGFX_STATE_WRITE_B |
                           BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_DST_ALPHA) |
                           BGFX_STATE_BLEND_EQUATION_SEPARATE(BGFX_STATE_BLEND_EQUATION_REVSUB, BGFX_STATE_BLEND_EQUATION_MAX)));
    CHECK_EQ(blended.constant, 0xFF800040u);
    CHECK(state_of(d, false, true, false).bits == 0);          // no colour in the pass

    d = {};
    d.depth.write = true;                                      // written without a test
    CHECK(state_of(d, false, true, false).bits == (BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_ALWAYS));
    d.depth.test = true;
    d.depth.compare = Compare::greater_equal;
    CHECK(state_of(d, false, true, false).bits == (BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_GEQUAL));
    CHECK(state_of(d, false, false, false).bits == 0);         // no depth buffer in the pass
    d.depth = {};
    d.depth.stencil = true;
    d.depth.stencil_compare = Compare::less;
    d.depth.stencil_reference = 0x81;
    d.depth.stencil_read_mask = 0x7F;
    d.depth.stencil_write_mask = 0xF0;
    d.depth.stencil_fail = StencilOp::invert;
    d.depth.stencil_depth_fail = StencilOp::decrement;
    d.depth.stencil_pass = StencilOp::replace;
    const State stencil = state_of(d, false, true, false);
    CHECK_EQ(stencil.stencil, uint32_t(BGFX_STENCIL_TEST_LESS | BGFX_STENCIL_FUNC_REF(0x81) | BGFX_STENCIL_FUNC_RMASK(0x7F) | BGFX_STENCIL_OP_FAIL_S_INVERT | BGFX_STENCIL_OP_FAIL_Z_DECRSAT | BGFX_STENCIL_OP_PASS_Z_REPLACE));
    CHECK_EQ(stencil.stencil_write, uint32_t(BGFX_STENCIL_FUNC_RMASK(0xF0)));

    d = {};
    d.cull = Cull::clockwise;
    CHECK((state_of(d, true, false, false).bits & BGFX_STATE_CULL_MASK) == BGFX_STATE_CULL_CW);
    CHECK((state_of(d, true, false, true).bits & BGFX_STATE_CULL_MASK) == BGFX_STATE_CULL_CCW);         // a mirror turns it round
    d.cull = Cull::counter_clockwise;
    CHECK((state_of(d, true, false, false).bits & BGFX_STATE_CULL_MASK) == BGFX_STATE_CULL_CCW);
    d.topology = Topology::lines;                              // which has no front
    CHECK((state_of(d, true, false, false).bits & (BGFX_STATE_CULL_MASK | BGFX_STATE_PT_MASK)) == BGFX_STATE_PT_LINES);

    Sampler s;
    s.min = Filter::linear, s.mag = Filter::point, s.mip = Filter::linear, s.mips = true, s.u = Wrap::clamp, s.v = Wrap::mirror;
    CHECK_EQ(sampler_flags(s), uint32_t(BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_MIRROR));
    s.mips = false;
    s.min = Filter::point;
    s.u = s.v = Wrap::repeat;
    CHECK_EQ(sampler_flags(s), uint32_t(BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT));
}

// The vertex stage does x' = x * scale.x + w * scale.z: followed by hand, a corner has to end up on the pixel that the viewport says.
TEST_CASE(places) {
    const Rect viewports[] = {{0, 0, 64, 48}, {10, 20, 30, 8}, {-16, -4, 128, 40}, {60, 40, 100, 100}};
    for (const Rect& view : viewports) {
        for (const ClipSpace& clip : {ClipSpace{false, false}, ClipSpace{true, false}, ClipSpace{true, true}}) {
            const Placement p = place(view, {}, 64, 48, clip, 0.125f);
            CHECK(!p.empty);
            const Float4 &scale = p.vectors[0], &depth = p.vectors[1];
            for (const auto& [x, y] : {std::pair{-1.0f, 1.0f}, std::pair{1.0f, -1.0f}, std::pair{0.25f, 0.5f}}) {
                const float w = 2, z = 0.25f * w;
                const double across = (x * w * scale.x + w * scale.z) / w, up = (y * w * scale.y + w * scale.w) / w;
                const double column = (across + 1) / 2 * 64, row = (clip.upside_down ? 1 + up : 1 - up) / 2 * 48;
                CHECK_NEAR(column, view.x + (x + 1) / 2 * view.width, 1e-4);
                CHECK_NEAR(row, view.y + (1 - y) / 2 * view.height, 1e-4);
                const double ahead = ((z + depth.z * w) * depth.x + w * depth.y) / w;
                CHECK_NEAR(clip.depth_from_minus_one ? (ahead + 1) / 2 : ahead, 0.375, 1e-6);
            }
        }
    }
    CHECK(same(place({}, {}, 64, 48, {}, 0).area, 0, 0, 64, 48));                       // nothing said: all of it
    CHECK(same(place({-16, -4, 128, 40}, {}, 64, 48, {}, 0).area, 0, 0, 64, 36));
    CHECK(same(place({10, 20, 30, 8}, {0, 22, 15, 100}, 64, 48, {}, 0).area, 10, 22, 5, 6));
    CHECK(same(place({10, 20, 30, 8}, {0, 22, 15, 100}, 64, 48, {true, true}, 0).scissor, 10, 20, 5, 6));         // counted from the other end: 48 - 22 - 6
    CHECK(place({10, 20, 30, 8}, {50, 0, 5, 48}, 64, 48, {}, 0).empty);
    CHECK(place({64, 0, 10, 10}, {}, 64, 48, {}, 0).empty);

    CHECK(same(letterbox(1920, 1080, 4.0f / 3), 240, 0, 1440, 1080));
    CHECK(same(letterbox(600, 800, 1), 0, 100, 600, 600));
    CHECK(same(letterbox(640, 480, 0), 0, 0, 640, 480));
}

TEST_CASE(vertices) {
    const Rect all{0, 0, 100, 100};
    const std::vector<Vertex> small = {corner(-0.5f, 0.5f), corner(0, 0.5f), corner(0, 0.25f)};          // from (25, 25) to (50, 37.5)
    CHECK(same(touched(small, all, all), 24, 24, 27, 15));
    CHECK(same(touched(small, all, {30, 0, 10, 100}), 30, 24, 10, 15));
    CHECK(same(touched(small, all, {80, 80, 10, 10}), 0, 0, 0, 0));
    std::vector<Vertex> behind = small;
    behind[1].w = -1;
    CHECK(same(touched(behind, all, all), 0, 0, 100, 100));    // nobody can say

    CHECK(bias_fits(small, 0.25f));
    CHECK(bias_fits(small, 0.5f));
    CHECK(!bias_fits(small, 0.51f));
    CHECK(!bias_fits(small, -0.51f));
    CHECK(!bias_fits(std::vector<Vertex>{corner(0, 0, 1.5f)}, -0.6f));                  // would bring back what is clipped

    std::vector<uint32_t> kept;
    const float none = std::numeric_limits<float>::quiet_NaN();
    std::vector<Vertex> seven(7, corner(0, 0));
    Primitives p = usable(Topology::triangles, seven, {}, kept);
    CHECK(p.count == 6 && p.indices.empty() && !p.beyond);
    seven[4].y = none;
    p = usable(Topology::triangles, seven, {}, kept);
    CHECK(p.count == 3 && std::vector<uint32_t>(p.indices.begin(), p.indices.end()) == (std::vector<uint32_t>{0, 1, 2}));
    p = usable(Topology::lines, seven, {}, kept);
    CHECK(p.count == 4 && p.indices.size() == 4 && p.indices[2] == 2);
    const std::vector<uint32_t> indices = {0, 1, 2, 0, 1, 7, 3, 2, 1, 5};
    p = usable(Topology::triangles, seven, indices, kept);
    CHECK(p.beyond && p.count == 6 && p.indices[3] == 3);
    seven[4].y = 0;
    p = usable(Topology::points, seven, std::vector<uint32_t>{6}, kept);
    CHECK(p.count == 1 && !p.beyond);
    CHECK_EQ(usable(Topology::triangles, std::span<const Vertex>(seven).first(2), {}, kept).count, 0u);

    // A point goes to the middle of its pixel: (12.9, 40.1) of 100 x 50 pixels to (12.5, 40.5).
    Vertex point = corner(12.9f / 50 - 1, 1 - 40.1f / 25);
    for (float* v : {&point.x, &point.y, &point.z, &point.w}) *v *= 3;
    centre_points(&point, 1, {7, 9, 100, 50});
    CHECK_NEAR((point.x / point.w + 1) * 50, 12.5, 1e-4);
    CHECK_NEAR((1 - point.y / point.w) * 25, 40.5, 1e-4);
    CHECK_NEAR(point.w, 3, 0);
}

TEST_CASE(formats) {
    CHECK_EQ(swap_red_and_blue(0x801F), 0xFC00);
    CHECK_EQ(swap_red_and_blue(0x03E0), 0x03E0);
    bgfx::Caps caps = {};
    for (auto& f : caps.formats) f = BGFX_CAPS_FORMAT_TEXTURE_2D | BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER;
    caps.rendererType = bgfx::RendererType::Vulkan;
    Formats best, second;
    std::string remarks;
    best.choose(caps, remarks);
    CHECK(remarks.empty());
    CHECK(best.of(Format::rgb5a1) == bgfx::TextureFormat::BGR5A1 && best.of(Format::r16) == bgfx::TextureFormat::R16 && best.of(Format::depth) == bgfx::TextureFormat::D24S8);
    for (auto f : {bgfx::TextureFormat::BGR5A1, bgfx::TextureFormat::R16, bgfx::TextureFormat::RGBA16F, bgfx::TextureFormat::D24S8}) caps.formats[f] = BGFX_CAPS_FORMAT_TEXTURE_2D;
    second.choose(caps, remarks);
    CHECK(!remarks.empty());
    CHECK(second.of(Format::rgb5a1) == bgfx::TextureFormat::RGBA8 && second.of(Format::r16) == bgfx::TextureFormat::R32F && second.of(Format::rgba16f) == bgfx::TextureFormat::RGBA32F && second.of(Format::depth) == bgfx::TextureFormat::D32FS8);
    for (Format f : {Format::rgba8, Format::rgb5a1, Format::r8, Format::r16, Format::rgba16f, Format::depth}) CHECK(second.drawable(f));

    // Whatever a layer gives comes back, with either choice: all the 65536 values of 16 bits.
    std::vector<uint16_t> all(65536), back(65536);
    for (uint32_t n = 0; n < 65536; ++n) all[n] = uint16_t(n);
    std::vector<uint8_t> host(65536 * 4);
    for (const Formats* formats : {&best, &second}) {
        for (Format f : {Format::rgb5a1, Format::r16}) {
            formats->to_host(f, reinterpret_cast<const uint8_t*>(all.data()), host.data(), 65536);
            formats->from_host(f, host.data(), reinterpret_cast<uint8_t*>(back.data()), 65536);
            CHECK(back == all);
        }
        formats->to_host(Format::rgba16f, reinterpret_cast<const uint8_t*>(all.data()), host.data(), 16384);
        formats->from_host(Format::rgba16f, host.data(), reinterpret_cast<uint8_t*>(back.data()), 16384);
        bool same_numbers = true;
        for (uint32_t n = 0; n < 65536; ++n) if ((n & 0x7C00) != 0x7C00) same_numbers = same_numbers && back[n] == all[n];                  // infinity and what is no number apart
        CHECK(same_numbers);
    }
    // 5 bits become 8 as the definition says: v / 31 * 255, to the nearest.
    const uint16_t one = 0x8000 | 3 << 10 | 17 << 5 | 30;
    uint8_t rgba[4];
    second.to_host(Format::rgb5a1, reinterpret_cast<const uint8_t*>(&one), rgba, 1);
    CHECK(rgba[0] == 247 && rgba[1] == 140 && rgba[2] == 25 && rgba[3] == 255);

    // The second choice later, for one format, and only once.
    CHECK(best.widen(Format::depth) && best.of(Format::depth) == bgfx::TextureFormat::D32FS8 && best.of(Format::r16) == bgfx::TextureFormat::R16);
    CHECK(!best.widen(Format::depth) && !best.widen(Format::rgba8) && !second.widen(Format::depth));
}

// The whole device, with calls that a layer makes and calls that it should not make. Nothing may stop the process, and what is wrong gives nothing.
TEST_CASE(without_a_graphics_card) {
    BgfxOptions options;
    options.renderer = "a renderer that nobody has";
    CHECK(create_bgfx_device(options) == nullptr);
#if defined(__APPLE__)
    options.renderer = "d3d11";
#else
    options.renderer = "metal";
#endif
    CHECK(create_bgfx_device(options) == nullptr);             // and not another one in its place
    options.renderer = "noop";
    options.view_limit = 5;                                    // so that it has to send frames off
    options.program_limit = 16;
    options.scratch_limit = 2;
    const std::unique_ptr<Device> made = create_bgfx_device(options);
    CHECK(made != nullptr);
    if (!made) return;
    Device& device = *made;
    CHECK(create_bgfx_device(options) == nullptr);             // one in a process
    CHECK(std::strstr(device.caps().name, "bgfx") != nullptr);
    CHECK(!device.caps().read_target);
    CHECK(resize_bgfx_device(device, 100, 100));
    CHECK(!resize_bgfx_device(*create_software_device(), 100, 100));

    CHECK(!device.create_texture({0, 4, 1, Format::rgba8, false}));
    CHECK(!device.create_texture({4, 4, 4, Format::rgba8, false}));
    CHECK(!device.create_texture({4, 4, 1, Format::count, false}));
    CHECK(!device.create_texture({device.caps().max_texture_size + 1, 4, 1, Format::rgba8, false}));
    PixelProgram broken;
    broken.color.source = Source::temp;                        // that nothing wrote
    CHECK(!device.create_program(broken));

    std::vector<uint8_t> pixels(kSceneSize * kSceneSize * 8);
    for (const Scene& scene : all_scenes()) CHECK(scene.draw(device).empty());         // it says that it has no pixels
    {
        scenes::Stage stage(device);
        std::vector<Program> programs;
        for (const OperationProgram& o : operation_programs()) programs.push_back(stage.program(o.program));
        for (const OperationProgram& o : texture_programs()) programs.push_back(stage.program(o.program));
        for (Program p : programs) CHECK(bool(p));
        const Program again = device.create_program(operation_programs()[0].program);
        CHECK(again == programs[0]);                           // the same program is the same thing
        device.destroy(again);
        const Texture other = stage.texture(64, 64, Format::rgba8, pixels.data());
        const Texture memory = device.create_texture({64, 64, 1, Format::rgb5a1, true});
        device.draw({});                                       // outside a pass
        for (int turn = 0; turn < 3; ++turn) {                 // more programs than may be ready at once
            stage.begin({0.3f, 0, 0, 0});
            for (Program p : programs) {
                DrawDesc d;
                d.program = p;
                for (Texture& t : d.textures) t = other;
                stage.draw(d, {scenes::vertex(0, 0), scenes::vertex(128, 0), scenes::vertex(0, 128)});
                d.textures[0] = stage.color;                   // what is drawn to: a copy is read
                d.depth.bias = 2;                              // out of the range: the pixel stage adds it
                d.depth.test = true;
                stage.draw(d, {scenes::vertex(0, 0), scenes::vertex(128, 0), scenes::vertex(0, 128)});
                device.update_texture(other, 0, {8, 8, 16, 16}, pixels.data(), 64);
            }
            device.copy(stage.color, {}, other, {}, Filter::point);        // inside a pass: refused
            CHECK(!device.read_back(stage.color, {}, pixels.data(), 256));
            device.end_pass();
            device.copy(stage.color, {}, other, {}, Filter::point);
            device.copy(stage.color, {0, 0, 32, 32}, stage.color, {16, 16, 32, 32}, Filter::point);
            device.copy(memory, {0, 0, 20, 20}, other, {0, 0, 64, 64}, Filter::linear);
            device.copy(other, {0, 0, 20, 20}, memory, {0, 0, 64, 64}, Filter::point);
            device.copy(stage.depth, {0, 0, 20, 20}, stage.depth, {30, 30, 20, 20}, Filter::point);
            device.copy(stage.depth, {}, other, {}, Filter::point);        // colour to depth: refused
            device.copy(other, {0, 0, 65, 1}, other, {}, Filter::point);   // outside: refused
            device.update_texture(stage.depth, 0, {4, 4, 8, 8}, pixels.data(), 32);
            device.present(stage.color, {});
        }
        device.destroy(memory);
        device.destroy(memory);                                // not there any more: a line in the log
        CHECK(!device.read_back(memory, {}, pixels.data(), 256));
    }
}

TEST_MAIN_BEGIN
RUN(states);
RUN(places);
RUN(vertices);
RUN(formats);
RUN(without_a_graphics_card);
TEST_MAIN_END
