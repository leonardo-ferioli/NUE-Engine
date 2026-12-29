// Texture coordinates of the stages: indirect textures, wraps, the coordinate of the stage before. The textures of these tests give another texel for every 1/128 of a
// texel, so that a coordinate which is off by one unit shows.
#include "test_shader_reference.hpp"

using namespace kit;

namespace {

// One stage that shows the texel of map 0 at coordinate 0, 256 texels to 1
State textured_state() {
    State s = plain_state();
    s.bp[0x00] = 1;
    s.bp[0x28] = 1 << 6;
    s.bp[0xC0] = 8 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19;        // d = texel
    s.bp[0xC1] = 4 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19;
    s.bp[0x88] = 255 | 255 << 10;
    s.bp[0x89] = 63 | 63 << 10;
    for (uint32_t i = 0; i < 16; ++i) s.bp[0x30 + i] = 255;
    return s;
}
struct Seen { int s = 0, t = 0; bool ok = false; };
// Where map 0 is read, with map 1 the same colour everywhere
Seen seen(const State& state, const PixelInput& in, Bytes indirect = {}) {
    Seen out;
    const PixelResult p = run_pixel(state, in, [&](uint32_t map, int s, int t) -> Bytes {
        if (map) return indirect;
        out.s = s, out.t = t;
        return {};
    });
    out.ok = p.ok;
    return out;
}
void random_indirect(Random& r, State& s) {
    put(s.bp[0], 16, 3, r.below(5));
    for (uint32_t i = 0x06; i < 0x0F; ++i) s.bp[i] = r.next() & 0xFFFFFF;
    for (uint32_t m = 0; m < 3; ++m) put(s.bp[0x06 + 3 * m], 22, 2, r.next()), put(s.bp[0x07 + 3 * m], 22, 2, r.chance(70) ? 3 : r.next()), put(s.bp[0x08 + 3 * m], 22, 1, r.chance(20));
    for (uint32_t n = 0; n < 16; ++n) {
        s.bp[0x10 + n] = r.next() & 0x1FFFFF;
        if (r.chance(30)) s.bp[0x10 + n] = 0;
        if (r.chance(40)) put(s.bp[0x10 + n], 13, 6, 0);
    }
    s.bp[0x25] = r.next() & 0xFFFF;
    s.bp[0x26] = r.next() & 0xFFFF;
    s.bp[0x27] = r.next() & 0xFFFFFF;
}

}  // namespace

TEST_CASE(a_plain_coordinate) {
    PixelInput in;
    in.coordinate[0][0] = 0.5f, in.coordinate[0][1] = -0.25f, in.coordinate[0][2] = 1;
    Seen at = seen(textured_state(), in);
    CHECK(at.ok);
    CHECK_EQ(at.s, 128 * 128);
    CHECK_EQ(at.t, -64 * 128);
    in.coordinate[0][2] = 2;                                        // projected
    at = seen(textured_state(), in);
    CHECK_EQ(at.s, 64 * 128);
    CHECK_EQ(at.t, -32 * 128);
    in.coordinate[0][2] = 0;                                        // not divided
    CHECK_EQ(seen(textured_state(), in).s, 128 * 128);
    in.coordinate[0][0] = (3 * 128 + 127.9f) / 128 / 256;           // the rest of a unit is cut off, not rounded
    in.coordinate[0][2] = 1;
    CHECK_EQ(seen(textured_state(), in).s, 3 * 128 + 127);
}

TEST_CASE(an_offset_by_hand) {
    State s = textured_state();
    s.bp[0x00] |= 1 << 16;
    s.bp[0x27] = 1;                                                 // the look-up: map 1, coordinate 0
    s.bp[0x06] = 512 | 1 << 22;                                     // s' = 0.5 s, t' = 0.25 t; the scale is 17: 1
    s.bp[0x07] = 256 << 11 | 0 << 22;
    s.bp[0x08] = 1 << 22;
    s.bp[0x10] = 1 << 9;                                            // matrix 0, no bias
    PixelInput in;
    in.coordinate[0][2] = 1;
    Seen at = seen(s, in, {0, 0, 100, 200});                        // s = alpha, t = blue
    CHECK(at.ok);
    CHECK_EQ(at.s, 200 * 512 >> 3);                                 // (0.5 * 200) texels of 128 units
    CHECK_EQ(at.t, 100 * 256 >> 3);
    s.bp[0x10] |= 7 << 4;                                           // minus 128
    at = seen(s, in, {0, 0, 100, 200});
    CHECK_EQ(at.s, 72 * 512 >> 3);
    CHECK_EQ(at.t, -28 * 256 >> 3);
    s.bp[0x10] = 1 << 9 | 1 << 2 | 7 << 4;                          // the upper five bits, plus 1
    at = seen(s, in, {0, 0, 100, 200});
    CHECK_EQ(at.s, 26 * 512 >> 3);
    CHECK_EQ(at.t, 13 * 256 >> 3);
    s.bp[0x10] = 1 << 9 | 1 << 11;                                  // the coordinate times s / 256
    in.coordinate[0][0] = 0.5f, in.coordinate[0][1] = 0.25f;
    at = seen(s, in, {0, 0, 100, 64});
    CHECK_EQ(at.s, 128 * 128 + 32 * 128);
    CHECK_EQ(at.t, 64 * 128 + 16 * 128);
    s.bp[0x10] |= 6 << 13 | 6 << 16;                                // wrapped to nothing: only the offset stays
    at = seen(s, in, {0, 0, 100, 64});
    CHECK_EQ(at.s, 32 * 128);
    CHECK_EQ(at.t, 16 * 128);
    s.bp[0x10] = 5 << 13 | 4 << 16;                                 // 16 texels, 32 texels
    in.coordinate[0][0] = 100.5f / 256, in.coordinate[0][1] = 100.5f / 256;
    at = seen(s, in);
    CHECK_EQ(at.s, 4 * 128 + 64);
    CHECK_EQ(at.t, 4 * 128 + 64);
}

TEST_CASE(random_indirect_stages) {
    Random r(4);
    int wrong = 0;
    for (int i = 0; i < 3000; ++i) {
        State s = plain_state();
        reference::random_sizes(r, s);
        reference::random_stages(r, s, 1 + r.below(5), 1 + r.below(8));
        random_indirect(r, s);
        for (uint32_t n = 0; n < 5; ++n) {
            if (r.chance(60)) put(s.bp[0x28 + n / 2], n & 1 ? 18 : 6, 1, 1);
            if (r.chance(30)) put(s.bp[0x28 + n / 2], n & 1 ? 19 : 7, 3, 5 + r.below(2));             // the bump alpha
            if (r.chance(50)) put(s.bp[0xC0 + 2 * n], 0, 4, 8 + r.below(4));
        }
        wrong += reference::differences("indirect", s, r, 3, reference::random_input);
    }
    CHECK_EQ(wrong, 0);
}

// The level of detail: of the coordinate as it is in the end, or (bit 19) of the one it was before the indirect texture
TEST_CASE(level_of_detail) {
    for (const bool plain : {false, true}) {
        State s = textured_state();
        s.bp[0x10] = 3 << 13 | (plain ? 1 << 19 : 0);               // s wraps after 64 texels
        Program program(make_pixel_shader(pixel_key(s)));
        PixelUniforms uniforms;
        fill(s, uniforms);
        std::array<Invocation, 4> quad;
        std::array<float, 4> across{}, down{};
        std::array<bool, 4> given{};
        for (size_t p = 0; p < 4; ++p) {
            PixelInput in;                                          // two texels to a pixel across, three down; the wrap lies between the two columns
            in.coordinate[0][0] = (63.0f + 2.0f * float(p & 1)) / 256, in.coordinate[0][1] = 3.0f * float(p >> 1) / 256, in.coordinate[0][2] = 1;
            in.place[0] = float(p & 1) + 0.5f, in.place[1] = float(p >> 1) + 0.5f;
            quad[p] = pixel_inputs(program, uniforms, in, scattered);
            quad[p].sample = [&, p](const SampleRequest& r) -> Vec4 {
                across[p] = r.dx[0] * 256, down[p] = r.dy[1] * 256, given[p] = r.has_gradient;
                return {};
            };
        }
        std::string error;
        CHECK(program.good && program.evaluator().run_quad(quad, &error));
        for (size_t p = 0; p < 4; ++p) {
            CHECK(given[p]);
            CHECK_NEAR(across[p], plain ? 2 : -62, 1e-3);
            CHECK_NEAR(down[p], 3, 1e-3);
        }
    }
}

TEST_MAIN_BEGIN
    RUN(a_plain_coordinate);
    RUN(an_offset_by_hand);
    RUN(random_indirect_stages);
    RUN(level_of_detail);
TEST_MAIN_END
