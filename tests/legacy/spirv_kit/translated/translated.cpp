// Shaders that Microsoft's compiler made out of HLSL and legacy_d3d11x translated, against the same HLSL written again in C++. Two independent hands: what the
// evaluator gets wrong in the way its own tests do not see shows here, and so does what the translator gets wrong.
#include "translated.hpp"
#include "fixtures.inc"

using namespace translated;

static const std::span<const unsigned char> kAll[] = {k_textured_vs, k_textured_ps, k_stress_vs, k_stress_ps, k_quad_vs, k_quad_ps, k_compute_cs, k_points_gs, k_multisampled_cs};

TEST_CASE(all_are_accepted) {
    dx::TranslateOptions usual, other;
    other.max_uniform_range = 64;
    other.draw_parameters = other.demote_discard = other.names = true;
    other.first_binding = 5;
    for (const auto& container : kAll)
        for (const dx::TranslateOptions& o : {usual, other}) {
            const Words module = translate(container, o).result.spirv;
            const std::string why = refusal(module);
            CHECK(why.empty());
            if (!why.empty()) std::printf("  shader %d: %s\n%s", int(&container - kAll), why.c_str(), disassemble(module).c_str());
        }
}

// textured.hlsl: a matrix, an array indexed at run time.
TEST_CASE(textured_vertices) {
    for (const uint32_t largest : {65536u, 64u}) {                     // the constants in uniform buffers, and in storage buffers
        dx::TranslateOptions o;
        o.max_uniform_range = largest;
        const Translated s = translate(k_textured_vs, o);
        std::vector<float> frame, palette;
        for (int i = 0; i < 20; ++i) frame.push_back(0.25f * float(i) - 1.5f);
        for (int i = 0; i < 64; ++i) palette.push_back(float(i) / 64);
        Invocation io;
        io.buffers[s.constants(0)] = bytes_of(frame);
        io.buffers[s.constants(3)] = bytes_of(palette);
        const std::vector<float> position{1.5f, -2, 0.5f}, uv{0.25f, 0.75f};
        put(io, s, "POSITION", 0, float_words(position));
        put(io, s, "TEXCOORD", 0, float_words(uv));
        put(io, s, "BLENDINDICES", 0, {0x25, 1, 2, 3});
        io.builtins[BiVertexIndex] = words(7);
        CHECK(run(s.result.spirv, io) && nothing_undefined(io));
        std::vector<double> place, colour;
        for (size_t i = 0; i < 4; ++i) {
            place.push_back(double(position[0]) * frame[4 * i] + double(position[1]) * frame[4 * i + 1] + double(position[2]) * frame[4 * i + 2] + frame[4 * i + 3]);
            colour.push_back(double(palette[4 * 5 + i]) * frame[16 + i]);
        }
        const Bits4 at = floats(io.position[0], io.position[1], io.position[2], io.position[3]);
        CHECK(close_to("SV_Position", place, at));
        CHECK(close_to("TEXCOORD0", {0.25, 0.75}, taken(io, s, "TEXCOORD", 0)));
        CHECK(close_to("COLOR0", colour, taken(io, s, "COLOR", 0)));
        CHECK(taken(io, s, "TEXCOORD", 1) == Words{7});
    }
}

// The same with a pixel shader: two textures far from each other, a discard, a branch on an integer.
TEST_CASE(textured_pixels) {
    for (const bool demote : {false, true}) {
        dx::TranslateOptions o;
        o.demote_discard = demote;
        const Translated s = translate(k_textured_ps, o);
        std::array<Invocation, 4> quad;
        std::array<std::array<float, 2>, 4> uv;
        std::array<std::array<float, 4>, 4> colour;
        const auto image_at = [&](size_t i) {
            SampleRequest r;
            for (size_t c = 0; c < 2; ++c) { r.at[c] = uv[i][c]; r.dx[c] = uv[1][c] - uv[0][c]; r.dy[c] = uv[2][c] - uv[0][c]; }
            r.has_gradient = true;
            return picture(0, 2, r);
        };
        const auto overlay_at = [&](size_t i) {
            SampleRequest r;
            r.at = {uv[i][0], uv[i][1]};
            r.lod = 1;
            r.has_lod = true;
            return picture(116, 2, r);
        };
        for (size_t i = 0; i < 4; ++i) uv[i] = {0.25f + 0.0625f * float(i & 1), 0.5f + 0.125f * float(i >> 1)};
        for (size_t i = 0; i < 4; ++i) {
            colour[i] = {0.5f, 1.25f, 0.75f, (i == 2 ? 0.125f : 0.5f + 0.125f * float(i)) - overlay_at(i)[3]};          // alpha comes out as the first number: pixel 2 is discarded
            colour[i][3] /= image_at(i)[3];
            put(quad[i], s, "TEXCOORD", 0, float_words({uv[i][0], uv[i][1]}));
            put(quad[i], s, "COLOR", 0, float_words({colour[i].begin(), colour[i].end()}));
            put(quad[i], s, "TEXCOORD", 1, {uint32_t(i)});
            show_pictures(quad[i], s);
        }
        CHECK(run_four(s, quad));
        for (size_t i = 0; i < 4; ++i) {
            CHECK(quad[i].discarded == (i == 2) && nothing_undefined(quad[i]));
            if (i == 2) continue;
            const Vec4 a = image_at(i), b = overlay_at(i);
            std::vector<double> c;
            for (size_t k = 0; k < 4; ++k) c.push_back(std::clamp(double(a[k]) * colour[i][k] + b[k], 0.0, 1.0));
            if (i & 1) std::swap(c[0], c[2]);
            CHECK(close_to("SV_Target0 of pixel " + std::to_string(i), c, quad[i].outputs[0]));
        }
    }
}

TEST_CASE(quad_vertices) {
    const Translated s = translate(k_quad_vs);
    const std::vector<float> constants{-0.5f, 0.25f, 0.75f, 1, 0.5f, 0.25f, 1, 0.75f, 0.625f, 1, 2, 0};
    for (uint32_t id = 0; id < 4; ++id)
        for (uint32_t instance = 0; instance < 3; ++instance) {
            Invocation io;
            io.buffers[s.constants(1)] = bytes_of(constants);
            io.builtins[BiVertexIndex] = words(id);
            io.builtins[BiInstanceIndex] = words(instance);
            CHECK(run(s.result.spirv, io) && nothing_undefined(io));
            const double x = id & 1, y = id >> 1, fade = 1 - 0.25 * instance;
            const Bits4 at = floats(io.position[0], io.position[1], io.position[2], io.position[3]);
            CHECK(close_to("SV_Position", {-0.5 + 1.25 * x + 0.1 * instance, 0.25 + 0.75 * y + 0.05 * instance, 0.625, 1}, at));
            CHECK(close_to("TEXCOORD0", {x, y}, taken(io, s, "TEXCOORD", 0)));
            CHECK(close_to("COLOR0", {0.5 * fade, 0.25 * fade, fade, 0.75 * fade}, taken(io, s, "COLOR", 0)));
        }
}

TEST_CASE(quad_pixels) {
    const Translated s = translate(k_quad_ps);
    for (const float textured : {0.0f, 1.0f}) {
        Invocation io;
        io.buffers[s.constants(1)] = bytes_of(std::vector<float>{0, 0, 0, 0, 0, 0, 0, 0, 0, textured, 2.5f, 0});
        put(io, s, "TEXCOORD", 0, float_words({0.25f, 0.875f}));
        put(io, s, "COLOR", 0, float_words({1, 0.5f, 0.25f, 0.75f}));
        show_pictures(io, s);
        CHECK(run(s.result.spirv, io) && nothing_undefined(io));
        SampleRequest r;
        r.at = {0.25f, 0.875f};
        r.lod = 2.5f;
        r.has_lod = true;
        const Vec4 c = textured != 0 ? picture(0, 0, r) : Vec4{1, 1, 1, 1};
        CHECK(close_to("SV_Target0", {c[0], 0.5 * c[1], 0.25 * c[2], 0.75 * c[3]}, io.outputs[0]));
        CHECK(close_to("SV_Target1", {0.25, 0.875, 0, 1}, io.outputs[1]));
    }
}

// multisampled.hlsl: a compute shader with a loop, that asks how many samples there are and writes two images.
TEST_CASE(a_resolve) {
    const Translated s = translate(k_multisampled_cs);
    const uint32_t id[] = {5, 6}, fragments = 0b01'11'00'10;             // the fragment of each of four samples, the first in the lowest bits
    Invocation io;
    io.builtins[BiGlobalInvocationId] = words(id[0], id[1], 0);
    io.images[s.binding(Slot::Texture, 0)] = {16, 8, 1, 1, 1, 4};
    show_pictures(io, s);
    io.sample_integers = [&](const SampleRequest& r) {
        CHECK(s.slot(r.texture) == 127 && r.fetch && r.has_lod && r.lod == 0 && r.at[0] == 5 && r.at[1] == 6);
        return words(fragments);
    };
    std::map<uint32_t, Bits4> written;                                 // by slot
    io.store = [&](const SampleRequest& r, const Bits4& texel) { CHECK(r.at[0] == 5 && r.at[1] == 6); written[s.slot(r.texture)] = texel; };
    CHECK(run(s.result.spirv, io) && nothing_undefined(io));
    std::vector<double> sum(4);
    for (uint32_t i = 0; i < 4; ++i) {
        SampleRequest r;
        r.at = {5, 6};
        r.fetch = true;
        r.sample = fragments >> 2 * i & 3;
        const Vec4 c = picture(0, 0, r);
        for (size_t k = 0; k < 4; ++k) sum[k] += double(c[k]) * (i + 1);
    }
    CHECK(written.contains(0) && close_to("resolved", sum, written[0]));
    CHECK(written.contains(1) && close_to("positions", {6.0 / 16, -2.0 / 16, 0, 0}, written[1]));      // sample 1 of 4, and sample 5, which is not there
}

TEST_CASE(stress_vertices) { check_stress_vertices(k_stress_vs); }
TEST_CASE(stress_pixels) { check_stress_pixels(k_stress_ps); }

// What the evaluator does not know, it says by name, after all that comes before.
TEST_CASE(what_is_not_known) {
    const Translated compute = translate(k_compute_cs), points = translate(k_points_gs);
    Invocation io;
    for (const dx::ShaderBinding& b : compute.result.bindings) io.buffers[b.binding].resize(1 << 16);
    CHECK(has(failure(compute.result.spirv, io), "OpImageTexelPointer: is not known to the evaluator"));
    Invocation point;
    point.buffers[points.constants(0)].resize(16);
    CHECK(has(failure(points.result.spirv, point), "OpEmitVertex: is not known to the evaluator"));
}

TEST_MAIN_BEGIN
RUN(all_are_accepted);
RUN(textured_vertices);
RUN(textured_pixels);
RUN(quad_vertices);
RUN(quad_pixels);
RUN(stress_vertices);
RUN(stress_pixels);
RUN(a_resolve);
RUN(what_is_not_known);
TEST_MAIN_END
