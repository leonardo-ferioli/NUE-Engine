// Keys: states that draw alike have the same one, states that do not have others. And what holds for every module: it loads, runs without doing anything that SPIR-V
// leaves open, and the two stages of a state fit together, also for registers that no game would write.
#include "test_shader_reference.hpp"

#include <algorithm>

using namespace kit;

namespace {
void random_registers(Random& r, State& s) {
    for (uint32_t& w : s.bp) w = r.next() & 0xFFFFFF;
    for (uint32_t& w : s.xf) w = r.next();
    for (auto* m : {&s.position_matrices, &s.post_matrices}) for (uint32_t& w : *m) w = r.chance(90) ? bits_of(r.plain(3)) : r.next();
    for (uint32_t& w : s.normal_matrices) w = r.chance(90) ? bits_of(r.plain(3)) : r.next();
    for (uint32_t& w : s.lights) w = r.chance(90) ? bits_of(r.plain(3)) : r.next();
    for (uint32_t n = 0; n < 8; ++n) s.tev_registers[n] = r.next() & 0xFFFFFF, s.tev_constants[n] = r.next() & 0xFFFFFF;
}
}  // namespace

TEST_CASE(what_no_stage_reads) {
    const State s = plain_state();                                  // one stage, without a texture
    const PixelKey key = pixel_key(s);
    const auto same = [&](uint32_t reg, uint32_t value) {
        State other = s;
        other.bp[reg] = value;
        return pixel_key(other) == key;
    };
    for (uint32_t n = 1; n < 16; ++n) CHECK(same(0xC0 + 2 * n, 0x123456) && same(0xC1 + 2 * n, 0x654321) && same(0x10 + n, 0x1FFFFF));
    for (uint32_t n = 1; n < 8; ++n) CHECK(same(0x28 + n, 0xABCDEF));
    CHECK(same(0x28, 0xFFF000));                                    // the second stage's half
    CHECK(same(0x28, 5 | 3 << 3));                                  // a map and a coordinate without a texture
    CHECK(same(0x28, 5 | 3 << 3 | 1 << 6));                         // a texture that the stage does not read
    CHECK(same(0x00, 3 | 2 << 16));                                 // coordinates and look-ups that nothing reads
    CHECK(same(0x10, 1 << 9 | 7 << 4));
    CHECK(same(0x27, 0x777777) && same(0x25, 0x1234) && same(0x26, 0x1234));
    CHECK(same(0xF6, s.bp[0xF6] | 0x3FF << 4 | 0x3FF << 14));       // constants
    CHECK(same(0xF8, 15) && same(0xFA, 15));                        // swap tables 1 to 3
    CHECK(same(0xF3, s.bp[0xF3] | 0x1234));                         // references of a test that always passes
    CHECK(same(0xEE, 0x12345) && same(0xEF, 0x12345) && same(0xF2, 0x12345) && same(0xE8, 1 << 10));       // fog that is off
    CHECK(same(0xF4, 0x12345) && same(0xF5, 2));                    // no Z texture
    CHECK(same(0x42, 0x180));                                       // a constant alpha in a frame buffer without alpha
    CHECK(same(0x43, 1 << 6));                                      // early depth when no pixel is thrown away
    // Numbers that are uniforms
    State other = s;
    for (uint32_t n = 0; n < 8; ++n) other.tev_registers[n] = other.tev_constants[n] = 0x123456, other.bp[0x88 + n % 4] = n * 1000, other.bp[0x06 + n] = 77 * n;
    CHECK(pixel_key(other) == key);
    // And some that are code
    CHECK(!same(0x00, 1 << 10));
    CHECK(!same(0xC0, s.bp[0xC0] ^ 1 << 19));
    CHECK(!same(0xC1, s.bp[0xC1] ^ 1 << 18));
    CHECK(!same(0x28, 1 << 7));                                     // the second colour
    CHECK(!same(0xF6, s.bp[0xF6] ^ 1));                             // swap table 0
    CHECK(!same(0xF3, 1 << 16 | 7 << 19));
    CHECK(!same(0xF1, 2 << 21));
    CHECK(!same(0x43, 1));
}

TEST_CASE(tests_that_come_out_the_same) {
    const auto key = [](uint32_t first, uint32_t second, uint32_t logic) {
        State s = plain_state();
        s.bp[0xF3] = 0x4080 | first << 16 | second << 19 | logic << 22;
        return pixel_key(s).alpha_test;
    };
    CHECK_EQ(key(4, 7, 0), key(4, 0, 1));                           // > and always; > or never
    CHECK_EQ(key(4, 7, 0), key(3, 7, 2));                           // <= is not always: >
    CHECK_EQ(key(4, 7, 0), key(4, 7, 3));
    CHECK_EQ(key(7, 7, 0), key(4, 7, 1));                           // or always
    CHECK_EQ(key(7, 7, 0), key(0, 0, 3));
    CHECK_EQ(key(0, 0, 0), key(4, 0, 0));
    CHECK(key(4, 7, 0) != key(7, 4, 0));                            // the other reference
    CHECK(key(4, 1, 0) != key(4, 1, 1));
}

TEST_CASE(what_no_vertex_shows) {
    State s = plain_state();
    s.bp[0x00] = 1;
    xf(s, 0x103F) = 1;
    xf(s, 0x1040) = 5 << 7;
    const uint32_t attributes = kHasNormal | kHasColor0 | kHasTexture0;
    const VertexKey key = vertex_key(s, attributes);
    const auto same = [&](uint32_t reg, uint32_t value) {
        State other = s;
        xf(other, reg) = value;
        return vertex_key(other, attributes) == key;
    };
    for (uint32_t n = 1; n < 8; ++n) CHECK(same(0x1040 + n, 0x1234) && same(0x1050 + n, 0x1234));
    CHECK(same(0x100F, 0x7FFF) && same(0x1011, 0x7FFF));            // the second channel
    CHECK(same(0x100E, 0x7FBC));                                    // lights of a channel without light
    CHECK(same(0x1050, 0x101));                                     // no second transform
    CHECK(same(0x100A, 1) && same(0x100C, 1) && same(0x1020, 1) && same(0x101A, 1));
    CHECK(vertex_key(s, attributes | kHasColor1 | kHasTangents | kHasTexture0 << 3) == key);        // attributes that nothing reads
    CHECK(vertex_key(s, kHasTexture0) == key);
    CHECK(!same(0x1040, 6 << 7));                                   // from coordinate 1, which is not there
    CHECK(!same(0x100E, 1));
    CHECK(!same(0x1009, 2));
    CHECK(!same(0x1012, 1));
    CHECK(vertex_key(s, 0) != key);
    State other = s;
    other.bp[0x00] = 2;                                             // the pixel stage reads one more
    CHECK(vertex_key(other, attributes) != key);
}

// Bits of the registers, turned one at a time: when the key stays the same, the picture has to
TEST_CASE(the_same_key_draws_the_same) {
    Random r(12);
    int wrong = 0, kept = 0;
    for (int i = 0; i < 1500; ++i) {
        State s = plain_state();
        reference::random_sizes(r, s);
        reference::random_stages(r, s, 1 + r.below(3), r.below(4));
        put(s.bp[0], 16, 3, r.below(3));
        for (uint32_t n = 0; n < 3; ++n) s.bp[0x10 + n] = r.chance(50) ? 0 : r.next() & 0x1FFFFF;
        const PixelKey key = pixel_key(s);
        Program program(make_pixel_shader(key));
        for (int k = 0; k < 6; ++k) {
            State other = s;
            constexpr uint32_t kOf[] = {0x00, 0x10, 0x11, 0x25, 0x27, 0x28, 0x29, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xF6, 0xF7, 0xF8, 0xFA, 0xF3, 0x41, 0x42};
            other.bp[kOf[r.below(uint32_t(std::size(kOf)))]] ^= 1u << r.below(24);
            if (pixel_key(other) != key) continue;
            ++kept;
            PixelUniforms uniforms;
            fill(other, uniforms);
            const PixelInput in = reference::random_input(r);
            const reference::Pixel want = reference::console_pixel(other, in, scattered);
            const PixelResult got = run_pixel(program, uniforms, in, scattered);
            if (!reference::shows(other, want, got) && wrong++ < 3) reference::tell("same key", other, want, got);
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(kept > 500);
}

TEST_CASE(any_registers_make_a_shader) {
    Random r(13);
    int refused = 0;
    for (int i = 0; i < 1500; ++i) {
        State s;
        random_registers(r, s);
        const uint32_t attributes = r.next() & 0xFFF;
        Program vertex(make_vertex_shader(vertex_key(s, attributes))), pixel(make_pixel_shader(pixel_key(s)));
        VertexUniforms vertex_uniforms;
        PixelUniforms pixel_uniforms;
        fill(s, vertex_uniforms);
        fill(s, pixel_uniforms);
        const VertexResult v = run_vertex(vertex, vertex_uniforms, random_vertex(r));
        PixelInput in = reference::random_input(r);
        if (v.ok && r.chance(50)) for (size_t t = 0; t < 8; ++t) for (size_t c = 0; c < 3; ++c) in.coordinate[t][c] = v.coordinate[t][c];
        const PixelResult p = run_pixel(pixel, pixel_uniforms, in, no_texture);
        refused += !v.ok || !p.ok;
        // What the pixel stage reads, the vertex stage of the same state writes
        const std::set<uint32_t> written = locations(vertex.shader.spirv, nue::legacy::spirv::Output), read = locations(pixel.shader.spirv, nue::legacy::spirv::Input);
        CHECK(std::includes(written.begin(), written.end(), read.begin(), read.end()));
        if (refused > 3) break;
    }
    CHECK_EQ(refused, 0);
    CHECK(Program(make_vertex_shader(VertexKey{})).good && Program(make_pixel_shader(PixelKey{})).good);
}

// Equal keys give equal words: a renderer may keep modules on disk
TEST_CASE(the_same_words_again) {
    Random r(14);
    for (int i = 0; i < 50; ++i) {
        State s;
        random_registers(r, s);
        CHECK(make_pixel_shader(pixel_key(s)).spirv == make_pixel_shader(pixel_key(s)).spirv);
        CHECK(make_vertex_shader(vertex_key(s, kEverything)).spirv == make_vertex_shader(vertex_key(s, kEverything)).spirv);
    }
}

TEST_CASE(attributes_of_a_draw) {
    State s;
    CHECK_EQ(drawn_attributes(s, 0), 0u);
    s.descriptor_low = 1 << 9 | 2 << 11 | 1 << 13;                  // position, an indexed normal, the first colour
    s.descriptor_high = 3 << 4;                                     // coordinate 2
    CHECK_EQ(drawn_attributes(s, 1), uint32_t(kHasNormal | kHasColor0 | kHasTexture0 << 2));
    s.format_a[1] = 1 << 9;                                         // three normals in this format
    CHECK_EQ(drawn_attributes(s, 1), uint32_t(kHasNormal | kHasTangents | kHasColor0 | kHasTexture0 << 2));
    CHECK_EQ(drawn_attributes(s, 0), uint32_t(kHasNormal | kHasColor0 | kHasTexture0 << 2));
}

TEST_MAIN_BEGIN
    RUN(what_no_stage_reads);
    RUN(tests_that_come_out_the_same);
    RUN(what_no_vertex_shows);
    RUN(the_same_key_draws_the_same);
    RUN(any_registers_make_a_shader);
    RUN(the_same_words_again);
    RUN(attributes_of_a_draw);
TEST_MAIN_END
