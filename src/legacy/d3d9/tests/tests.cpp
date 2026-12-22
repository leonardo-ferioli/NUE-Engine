// Unit tests of nue_d3d9: formats, generated fixed-function programs, the layer on a null Gpu (no window, no GPU, no game data).
#include "nue/d3d9_gfx_provider.hpp"
#include <thread>
#include "layer/fixed_function.hpp"
#include "layer/formats.hpp"
#include "nue/d3d9_layer.hpp"
#include "nue/null_gpu.hpp"
#include "nue/shader/d3d9_shader.hpp"
#include "nue/shader/d3d9_to_spirv.hpp"
#include "nue/window_fit.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

using namespace nue;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// A Gpu that remembers the last draw.
class RecordingGpu : public NullGpu {
public:
    void draw(const gpu::DrawDesc& d) override { last = d; layout.assign(d.layout.begin(), d.layout.end()); last.layout = layout; NullGpu::draw(d); ++seen; }
    void begin_pass(const gpu::PassDesc& p) override { last_pass = p; NullGpu::begin_pass(p); }
    gpu::PassDesc last_pass;
    gpu::DrawDesc last;
    std::vector<gpu::VertexAttribute> layout;
    int seen = 0;
};

static void test_formats() {
    using namespace d3d9;
    const FormatInfo& dxt1 = format_info(0x31545844);   // 'DXT1'
    CHECK(dxt1.valid && dxt1.compressed && dxt1.block_bytes == 8);
    CHECK(level_bytes(dxt1, 5, 5) == 32);              // 2x2 blocks of 8 bytes
    CHECK(level_pitch(format_info(21), 100) == 400);
    CHECK(mip_count(256, 64) == 9);
    // one BC1 block: colour0 = pure red (565 0xF800), colour1 = pure blue, every index 0 -> every texel is colour0
    const uint8_t block[8] = {0x00, 0xF8, 0x1F, 0x00, 0, 0, 0, 0};
    std::vector<std::byte> out;
    uint32_t pitch = 0;
    convert_pixels(dxt1, gpu::Format::rgba8, block, 8, 4, 4, out, pitch);
    CHECK(pitch == 16 && out.size() == 64);
    CHECK(uint8_t(out[0]) == 255 && uint8_t(out[1]) == 0 && uint8_t(out[2]) == 0 && uint8_t(out[3]) == 255);
    // X8R8G8B8 -> BGRA8 forces alpha to 255
    const uint8_t xrgb[4] = {1, 2, 3, 0};
    convert_pixels(format_info(22), gpu::Format::bgra8, xrgb, 4, 1, 1, out, pitch);
    CHECK(uint8_t(out[0]) == 1 && uint8_t(out[2]) == 3 && uint8_t(out[3]) == 255);
    // L8 -> RGBA8
    const uint8_t l8[1] = {77};
    convert_pixels(format_info(50), gpu::Format::rgba8, l8, 1, 1, 1, out, pitch);
    CHECK(uint8_t(out[0]) == 77 && uint8_t(out[1]) == 77 && uint8_t(out[3]) == 255);
}

static void test_fixed_function_programs() {
    using namespace d3d9;
    FfVertexKey vk;
    vk.in.diffuse = true; vk.in.texcoord_present_mask = 1; vk.stages = 2; vk.fog_mode = 1;
    vk.transform_count[0] = 2;
    shader::Program vs = build_ff_vertex(vk);
    shader::TranslateOptions options;
    shader::TranslateResult result;
    CHECK(shader::translate_to_spirv(vs, options, result));
    CHECK(!result.spirv.empty() && result.spirv[0] == 0x07230203);
    FfPixelKey pk;
    pk.stage_count = 2;
    pk.stage[0].color_op = 4; pk.stage[0].color_arg1 = 2; pk.stage[0].color_arg2 = 0; pk.stage[0].alpha_op = 2; pk.stage[0].alpha_arg1 = 2; pk.stage[0].texture = true;
    pk.stage[1].color_op = 7; pk.stage[1].color_arg1 = 1; pk.stage[1].color_arg2 = 3; pk.stage[1].alpha_op = 1;
    shader::Program ps = build_ff_pixel(pk);
    shader::TranslateResult pr;
    CHECK(shader::translate_to_spirv(ps, options, pr));
    CHECK((pr.sampler_mask & 1) != 0);
    CHECK(vk.hash() != FfVertexKey{}.hash());
}

struct Scene {
    std::unique_ptr<d3d9::Layer> layer;
    d3d9::BufferId vb, ib;
};

static Scene make_scene(RecordingGpu& gpu) {
    Scene s;
    s.layer = d3d9::create_layer(gpu);
    d3d9::DeviceParams p;
    p.back_width = 640; p.back_height = 480; p.back_format = 22; p.depth_format = 75;
    s.layer->reset(p);
    s.layer->back_buffer(0, 0);
    // three vertices: XYZ + DIFFUSE (FVF 0x42), 16 bytes each
    s.vb = s.layer->create_vertex_buffer(48, 8, 0x42, 1).value;
    auto lock = s.layer->lock_buffer(s.vb, 0, 0, 0);
    float v[3][3] = {{0, 0, 0.5f}, {1, 0, 0.5f}, {0, 1, 0.5f}};
    for (int i = 0; i < 3; ++i) { std::memcpy(lock.value.data + i * 16, v[i], 12); const uint32_t c = 0xFF00FF00; std::memcpy(lock.value.data + i * 16 + 12, &c, 4); }
    s.layer->unlock_buffer(s.vb);
    s.ib = s.layer->create_index_buffer(6, 8, 101, 1).value;
    auto il = s.layer->lock_buffer(s.ib, 0, 0, 0);
    const uint16_t idx[3] = {0, 1, 2};
    std::memcpy(il.value.data, idx, 6);
    s.layer->unlock_buffer(s.ib);
    return s;
}

static void draw_triangle(Scene& s, bool depth_test) {
    s.layer->set_render_state(7, depth_test ? 1 : 0);   // D3DRS_ZENABLE
    s.layer->set_stream_source(0, s.vb, 0, 16);
    s.layer->set_indices(s.ib);
    s.layer->set_fvf(0x42);
    s.layer->clear({}, 3, 0xFF000000, 1.0f, 0);
    s.layer->draw_indexed(4, 0, 0, 3, 0, 1);
    s.layer->present();
}

static void test_layer_null_gpu() {
    RecordingGpu g1, g2;
    Scene a = make_scene(g1), b = make_scene(g2);
    draw_triangle(a, true);
    draw_triangle(b, true);
    CHECK(g1.seen == 1);
    CHECK(g1.draws == 1 && g1.frames == 1 && g1.passes == 2);   // the frame, plus the pass that clears the alpha of the X8R8G8B8 backbuffer at reset
    CHECK(g1.last.topology == gpu::Topology::triangles);
    CHECK(g1.last.index_count == 3 && g1.last.vertex_stride[0] == 16);
    CHECK(g1.layout.size() == 2 && g1.layout[0].semantic == 0 && g1.layout[1].semantic == 10);   // position, colour
    CHECK(g1.last.depth_stencil.depth_test);
    CHECK(a.layer->stats().draws_fixed_function == 1);   // no shaders bound: the generated fixed-function pipeline
    CHECK(g1.call_hash == g2.call_hash);                 // deterministic
    // a state change reaches the draw
    RecordingGpu g3;
    Scene c = make_scene(g3);
    draw_triangle(c, false);
    CHECK(!g3.last.depth_stencil.depth_test);
    CHECK(g3.call_hash != g1.call_hash);
}

static void test_state_blocks() {
    RecordingGpu g;
    Scene s = make_scene(g);
    s.layer->set_render_state(27, 0);                    // alpha blend off
    auto id = s.layer->begin_state_block();
    s.layer->set_render_state(27, 1);                    // recorded, not applied
    s.layer->end_state_block(id);
    draw_triangle(s, true);
    CHECK(!g.last.blend.enable);
    s.layer->apply(id);
    draw_triangle(s, true);
    CHECK(g.last.blend.enable);
    // applying a block invalidates the program only when what selects it changes (the same rules as the setters)
    CHECK(s.layer->stats().state_block_applies == 1 && s.layer->stats().state_block_program_changes == 0);
    auto fvf_block = s.layer->begin_state_block();
    s.layer->set_fvf(0x142);                             // XYZ + DIFFUSE + one texture coordinate set
    s.layer->end_state_block(fvf_block);
    s.layer->apply(fvf_block);
    CHECK(s.layer->stats().state_block_program_changes == 1);
    s.layer->apply(fvf_block);                           // the same values again: nothing changes
    CHECK(s.layer->stats().state_block_program_changes == 1);
    s.layer->set_fvf(0x42);
    s.layer->apply(fvf_block);
    CHECK(s.layer->stats().state_block_program_changes == 2);
    draw_triangle(s, true);                              // draw_triangle sets FVF 0x42 again: the draw has its own program
    CHECK(g.last.vertex_stride[0] == 16 && g.layout.size() == 2);
}

static void test_dynamic_buffer_policy() {
    RecordingGpu g;
    Scene s = make_scene(g);
    draw_triangle(s, true);
    CHECK(s.layer->stats().static_buffer_uploads == 2);          // vertex and index buffer, once
    draw_triangle(s, true);
    CHECK(s.layer->stats().static_buffer_uploads == 2);          // unchanged: the same GPU buffers are reused
    // rewritten after being drawn from, repeatedly: the buffer becomes a transient-copy buffer
    for (int i = 0; i < 4; ++i) {
        auto lock = s.layer->lock_buffer(s.vb, 0, 0, d3d9::lock_discard);
        lock.value.data[0] = std::byte(i);
        s.layer->unlock_buffer(s.vb);
        draw_triangle(s, true);
    }
    CHECK(s.layer->stats().transient_copies >= 1);
}

// A managed texture shows what it holds when it is locked again (a game that changes part of a level gets the rest as it was), a texture that is
// written in two lock/unlock steps keeps both, and UpdateTexture copies a system-memory texture to a default-pool one.
static void test_texture_contents() {
    RecordingGpu g;
    Scene s = make_scene(g);
    auto& L = *s.layer;
    const auto t = L.create_texture(8, 8, 1, 0, 21, 1).value;   // A8R8G8B8, managed
    auto lock = L.lock_texture(t, 0, 0, nullptr, 0);
    CHECK(bool(lock));
    for (int i = 0; i < 8 * 8; ++i) { const uint32_t v = 0xFF000000u | uint32_t(i); std::memcpy(lock.value.data + i * 4, &v, 4); }
    L.unlock_texture(t, 0, 0);
    const int32_t rect[4] = {2, 2, 4, 4};
    lock = L.lock_texture(t, 0, 0, rect, 0);   // a part, without DISCARD: the texels that are there come back
    uint32_t first = 0;
    std::memcpy(&first, lock.value.data, 4);
    CHECK(first == (0xFF000000u | uint32_t(2 * 8 + 2)));
    L.unlock_texture(t, 0, 0);
    lock = L.lock_texture(t, 0, 0, nullptr, 0);   // the whole level again: the first write is still there outside the part
    uint32_t last = 0;
    std::memcpy(&last, lock.value.data + 63 * 4, 4);
    CHECK(last == (0xFF000000u | 63u));
    L.unlock_texture(t, 0, 0);
    CHECK(L.stats().relocks_with_data == 2);
    // system memory -> default pool
    const auto sys = L.create_texture(8, 8, 1, 0, 21, 2).value;
    const auto dst = L.create_texture(8, 8, 1, 0, 21, 0).value;
    lock = L.lock_texture(sys, 0, 0, nullptr, 0);
    std::memset(lock.value.data, 0x7F, 8 * 8 * 4);
    L.unlock_texture(sys, 0, 0);
    const uint64_t before = L.stats().texture_uploads;
    CHECK(L.update_texture(sys, dst) == Status::ok);
    CHECK(L.stats().texture_uploads == before + 1);
    // a level without data locked without DISCARD starts from zeros
    const auto fresh = L.create_texture(4, 4, 1, 0, 21, 1).value;
    lock = L.lock_texture(fresh, 0, 0, nullptr, 0);
    bool zeros = true;
    for (int i = 0; i < 4 * 4 * 4; ++i) zeros = zeros && lock.value.data[i] == std::byte{0};
    CHECK(zeros);
    L.unlock_texture(fresh, 0, 0);
    // the report lists what a frame used
    L.request_texture_report();
    L.present();
    L.set_texture(0, t);
    L.present();
    CHECK(!L.take_texture_report().empty());
}

// A picture is fitted into the visible area without distortion, never larger than the area, centred, for the usual desktop shapes.
static void test_window_fit() {
    struct Case { uint32_t cw, ch, aw, ah; uint32_t ew, eh; } cases[] = {
        {1280, 720, 2496, 1664, 2496, 1404},   // 16:9 picture on a 3:2 desktop (the reported case: 2958x1664 before): fit the width, bars above and below
        {1280, 720, 1920, 1080, 1920, 1080},   // 16:9 on 16:9: fills
        {1280, 720, 1920, 1200, 1920, 1080},   // 16:9 on 16:10
        {1280, 720, 3440, 1440, 2560, 1440},   // 16:9 on 21:9: bars left and right
        {1280, 720, 1024, 768, 1024, 576},     // 16:9 on 4:3
        {1024, 768, 1920, 1080, 1440, 1080},   // 4:3 on 16:9
        {2496, 1664, 2496, 1664, 2496, 1664},  // the desktop resolution itself
    };
    for (const Case& c : cases) {
        const nue::FitRect r = nue::fit_aspect(c.cw, c.ch, 0, 0, c.aw, c.ah);
        std::printf("fit %ux%u into %ux%u -> %ux%u at %d,%d%c", c.cw, c.ch, c.aw, c.ah, r.width, r.height, r.x, r.y, 10);
        CHECK(r.width == c.ew && r.height == c.eh);
        CHECK(r.width <= c.aw && r.height <= c.ah);
        CHECK(r.x == int32_t((c.aw - r.width) / 2) && r.y == int32_t((c.ah - r.height) / 2));
    }
    const nue::FitRect offset = nue::fit_aspect(1280, 720, 100, 50, 800, 800);   // an area that starts away from the origin
    CHECK(offset.width == 800 && offset.height == 450 && offset.x == 100 && offset.y == 50 + 175);
}

// The engine's graphics context as the dll sees it (nue/d3d9_gfx_provider.hpp): states, Reset, the resize mailbox, the shader cache folder.
struct StubProvider final : d3d9::GfxProvider {
    d3d9::GfxState current = d3d9::GfxState::ok;
    bool reset_succeeds = true, owns = false;
    int resets = 0;
    std::string cache;
    d3d9::GfxState state() const override { return current; }
    bool reset_device() override { ++resets; if (reset_succeeds) current = d3d9::GfxState::ok; return reset_succeeds; }
    bool owns_bgfx() const override { return owns; }
    std::string shader_cache_dir() const override { return cache; }
};

static void test_gfx_provider() {
    using d3d9::GfxState;
    CHECK(d3d9::cooperative_level(nullptr) == Status::ok);   // no engine: as the dll always did
    StubProvider p;
    CHECK(d3d9::cooperative_level(&p) == Status::ok);
    p.current = GfxState::needs_reset;
    CHECK(d3d9::cooperative_level(&p) == Status::device_not_reset);
    p.current = GfxState::lost;
    CHECK(d3d9::cooperative_level(&p) == Status::device_lost);

    bool was_reset = true;
    CHECK(d3d9::prepare_reset(nullptr, was_reset) == Status::ok && !was_reset);
    p.current = GfxState::lost;
    CHECK(d3d9::prepare_reset(&p, was_reset) == Status::device_lost && !was_reset && p.resets == 0);   // suspended or lost: Reset fails, nothing is reset
    p.current = GfxState::needs_reset;
    CHECK(d3d9::prepare_reset(&p, was_reset) == Status::ok && was_reset && p.resets == 1 && p.current == GfxState::ok);
    CHECK(d3d9::prepare_reset(&p, was_reset) == Status::ok && !was_reset && p.resets == 1);   // already fine: no second reset
    p.current = GfxState::needs_reset; p.reset_succeeds = false;
    CHECK(d3d9::prepare_reset(&p, was_reset) == Status::device_lost && !was_reset);

    d3d9::WindowSizeMailbox box;
    uint32_t w = 0, h = 0;
    CHECK(!box.take(w, h));
    box.post(800, 600); box.post(1920, 1080);   // only the newest size counts
    CHECK(box.take(w, h) && w == 1920 && h == 1080);
    CHECK(!box.take(w, h));
    std::thread poster([&] { for (uint32_t i = 1; i <= 1000; ++i) box.post(i, i * 2); });
    poster.join();
    CHECK(box.take(w, h) && w == 1000 && h == 2000);
    box.post(65535, 65535);
    CHECK(box.take(w, h) && w == 65535 && h == 65535);

    CHECK(d3d9::choose_shader_cache_dir("from_ini", &p, "next_to_dll") == "from_ini");
    p.cache = "engine_cache";
    CHECK(d3d9::choose_shader_cache_dir("", &p, "next_to_dll") == "engine_cache");
    p.cache.clear();
    CHECK(d3d9::choose_shader_cache_dir("", &p, "next_to_dll") == "next_to_dll");
    CHECK(d3d9::choose_shader_cache_dir("", nullptr, "next_to_dll") == "next_to_dll");
}

// Programs with a fixed-function half go to the program list too, and a later layer makes them as soon as it reads the list.
static void test_program_list_fixed_function() {
    const std::string list = "nue_test_programs.txt";
    std::remove(list.c_str());
    d3d9::LayerOptions lo;
    lo.program_list = list;
    {
        RecordingGpu g;
        Scene s;
        s.layer = d3d9::create_layer(g, lo);
        d3d9::DeviceParams p;
        p.back_width = 640; p.back_height = 480; p.back_format = 22; p.depth_format = 75;
        s.layer->reset(p);
        s.vb = s.layer->create_vertex_buffer(48, 8, 0x42, 1).value;
        auto vl = s.layer->lock_buffer(s.vb, 0, 0, 0);
        std::memset(vl.value.data, 0, 48);
        s.layer->unlock_buffer(s.vb);
        s.ib = s.layer->create_index_buffer(6, 8, 101, 1).value;
        auto il = s.layer->lock_buffer(s.ib, 0, 0, 0);
        const uint16_t idx[3] = {0, 1, 2};
        std::memcpy(il.value.data, idx, 6);
        s.layer->unlock_buffer(s.ib);
        draw_triangle(s, true);
        CHECK(s.layer->stats().programs == 1 && s.layer->stats().programs_ahead == 0);
    }
    std::string text;
    if (FILE* f = std::fopen(list.c_str(), "rb")) { char buf[2048]; size_t n = std::fread(buf, 1, sizeof buf, f); text.assign(buf, n); std::fclose(f); }
    CHECK(text.find(" v:") != std::string::npos && text.find(" p:") != std::string::npos);
    {
        RecordingGpu g;
        auto layer = d3d9::create_layer(g, lo);
        CHECK(layer->stats().programs_ahead == 1);   // both halves fixed-function: made when the list is read
    }
    std::remove(list.c_str());
}

// A pass whose first draw fills its target (a quad of exactly -1..1 through a vertex program that copies the position, no blending) starts with a
// clear instead of loading the target; a quad a hair smaller, or blending, keep the load.
static void test_fill_quad_skips_load() {
    RecordingGpu g;
    Scene s = make_scene(g);
    auto& L = *s.layer;
    const uint32_t vs_tokens[] = {0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u, 0x00000001u, 0xC00F0000u, 0x90E40000u, 0x0000FFFFu};   // vs_1_1; dcl_position v0; mov oPos, v0
    auto vs = L.create_vertex_shader(vs_tokens);
    CHECK(bool(vs));
    const uint8_t elements[] = {0, 0, 0, 0, 2, 0, 0, 0, 0xFF, 0, 0, 0, 17, 0, 0, 0};   // FLOAT3 POSITION at 0; D3DDECL_END
    auto decl = L.create_vertex_declaration(elements);
    CHECK(bool(decl));
    const auto rt = L.create_render_target(64, 64, 21, 0, false).value;
    auto draw_quad = [&](float edge) {
        L.set_render_target(0, rt);
        L.set_depth_stencil({});
        L.set_vertex_shader(vs.value);
        L.set_vertex_declaration(decl.value);
        L.set_render_state(22, 1);   // cull none
        const float q[4][3] = {{-edge, edge, 0.5f}, {edge, edge, 0.5f}, {edge, -edge, 0.5f}, {-edge, -edge, 0.5f}};
        L.draw_up(6, 2, Bytes(reinterpret_cast<const std::byte*>(q), sizeof q), 12);
        L.set_render_target(0, L.back_buffer(0, 0).value);   // ends the pass
        L.clear({}, 1, 0, 1.0f, 0);
    };
    const uint64_t skipped = L.stats().color_loads_skipped;
    draw_quad(1.0f);
    CHECK(g.seen >= 1 && g.last.covers_target);
    CHECK(L.stats().color_loads_skipped == skipped + 1);
    draw_quad(0.999f);
    CHECK(!g.last.covers_target && L.stats().color_loads_skipped == skipped + 1);
    L.set_render_state(27, 1); L.set_render_state(19, 5); L.set_render_state(20, 6);   // alpha blending: reads the target
    draw_quad(1.0f);
    CHECK(!g.last.covers_target && L.stats().color_loads_skipped == skipped + 1);
    L.set_render_state(27, 0);
}

// A full-target quad whose pixel program copies stage 0's texture (tex t0; mul r0, t0, c0 with c0 = 1) with texture coordinates on the texel centres
// is marked as an exact copy of that texture (DrawDesc::copy_source); c0 = 0.5 is not a copy.
static void test_exact_copy_marked() {
    RecordingGpu g;
    Scene s = make_scene(g);
    auto& L = *s.layer;
    const uint32_t vs_tokens[] = {0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u, 0x0000001Fu, 0x80000005u, 0x900F0001u,
                                  0x00000001u, 0xC00F0000u, 0x90E40000u, 0x00000001u, 0xE0030000u, 0x90E40001u, 0x0000FFFFu};   // mov oPos, v0; mov oT0.xy, v1
    const uint32_t ps_tokens[] = {0xFFFF0101u, 0x00000042u, 0xB00F0000u, 0x00000005u, 0x800F0000u, 0xB0E40000u, 0xA0E40000u, 0x0000FFFFu};   // tex t0; mul r0, t0, c0
    auto vs = L.create_vertex_shader(vs_tokens);
    auto ps = L.create_pixel_shader(ps_tokens);
    CHECK(bool(vs) && bool(ps));
    const uint8_t elements[] = {0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 12, 0, 1, 0, 5, 0, 0xFF, 0, 0, 0, 17, 0, 0, 0};   // FLOAT3 POSITION at 0, FLOAT2 TEXCOORD at 12
    auto decl = L.create_vertex_declaration(elements);
    CHECK(bool(decl));
    const auto rt = L.create_render_target(64, 64, 21, 0, false).value;
    const auto source = L.create_texture(64, 64, 1, 0, 21, 1).value;
    auto lock = L.lock_texture(source, 0, 0, nullptr, 0);
    if (lock) std::memset(lock.value.data, 0x40, 64 * 64 * 4);
    L.unlock_texture(source, 0, 0);
    auto copy = [&](float c0) {
        L.set_render_target(0, rt);
        L.set_depth_stencil({});
        L.set_vertex_shader(vs.value); L.set_pixel_shader(ps.value);
        L.set_vertex_declaration(decl.value);
        L.set_render_state(22, 1);
        L.set_texture(0, source);
        L.set_sampler_state(0, 5, 2); L.set_sampler_state(0, 6, 2); L.set_sampler_state(0, 7, 0);   // linear, no mips
        const d3d9::Float4 k[1] = {{c0, c0, c0, c0}};
        L.set_pixel_shader_constants_f(0, k);
        const float h = 0.5f / 64.0f;
        const float q[4][5] = {{-1, 1, 0.5f, h, h}, {1, 1, 0.5f, 1 + h, h}, {1, -1, 0.5f, 1 + h, 1 + h}, {-1, -1, 0.5f, h, 1 + h}};
        L.draw_up(6, 2, Bytes(reinterpret_cast<const std::byte*>(q), sizeof q), 20);
        L.set_render_target(0, L.back_buffer(0, 0).value);   // ends the pass
        L.clear({}, 1, 0, 1.0f, 0);
        L.set_pixel_shader({}); L.set_vertex_shader({});
    };
    copy(1.0f);
    CHECK(g.last.covers_target && bool(g.last.copy_source));
    copy(0.5f);
    CHECK(g.last.covers_target && !g.last.copy_source);
}

int main() {
    test_formats();
    test_fixed_function_programs();
    test_layer_null_gpu();
    test_state_blocks();
    test_dynamic_buffer_policy();
    test_window_fit();
    test_texture_contents();
    test_program_list_fixed_function();
    test_fill_quad_skips_load();
    test_exact_copy_marked();
    test_gfx_provider();
    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("PASS nue_d3d9 tests\n");
    return 0;
}
