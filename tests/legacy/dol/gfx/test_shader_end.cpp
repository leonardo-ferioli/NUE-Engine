// After the last stage: alpha test, fog, Z textures, dither, the bits of the frame buffer and the alpha that is written instead of the one that blends.
#include "test_shader_reference.hpp"

using namespace kit;

namespace {
PixelInput with_alpha(int alpha, float depth = 0.5f) {
    PixelInput in;
    for (size_t i = 0; i < 3; ++i) in.color[0][i] = float(40 + 80 * i) / 255;
    in.color[0][3] = float(alpha) / 255;
    in.place[2] = depth;
    return in;
}
// 20 bits of a float, as the fog's registers have them
uint32_t fog_bits(float v) { return bits_of(v) >> 31 << 19 | (bits_of(v) >> 12 & 0x7FFFF); }
void rgba6(State& s) { put(s.bp[0x43], 0, 3, 1); }
}  // namespace

TEST_CASE(alpha_tests) {
    Random r(5);
    int wrong = 0, kept = 0, gone = 0;
    for (uint32_t set = 0; set < 256; ++set) {
        State s = plain_state();
        const uint32_t a = r.below(256), b = r.chance(30) ? a : r.below(256);
        s.bp[0xF3] = a | b << 8 | (set & 7) << 16 | (set >> 3 & 7) << 19 | (set >> 6) << 22;
        Program program(make_pixel_shader(pixel_key(s)));
        PixelUniforms uniforms;
        fill(s, uniforms);
        for (const int alpha : {0, 1, int(a), int(b), int(a) - 1, int(b) + 1, 255}) {
            if (alpha < 0 || alpha > 255) continue;
            const PixelInput in = with_alpha(alpha);
            const reference::Pixel want = reference::console_pixel(s, in, scattered);
            const PixelResult got = run_pixel(program, uniforms, in, scattered);
            (want.gone ? gone : kept) += 1;
            if (!reference::shows(s, want, got) && wrong++ < 3) reference::tell("alpha test", s, want, got);
        }
        if (program.shader.uses_discard) continue;
        CHECK(!reference::console_pixel(s, with_alpha(0), scattered).gone && !reference::console_pixel(s, with_alpha(255), scattered).gone);
    }
    CHECK_EQ(wrong, 0);
    CHECK(kept > 300 && gone > 300);
}

TEST_CASE(an_alpha_of_one_blends_as_none) {
    State s = plain_state();
    CHECK_EQ(reference::as_kept(run_pixel(s, with_alpha(1)).color[3], false), 0);
    CHECK_EQ(reference::as_kept(run_pixel(s, with_alpha(2)).color[3], false), 2);
    s.bp[0xF3] = 1 | 6 << 16 | 7 << 19;                             // >= 1: it passes the test all the same
    CHECK(!run_pixel(s, with_alpha(1)).gone);
    CHECK(run_pixel(s, with_alpha(0)).gone);
}

// Black fog over a white pixel shows how much there is of it
TEST_CASE(fog_by_hand) {
    State s = plain_state();
    s.bp[0xC0] = 12 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19;
    const auto left = [&](uint32_t type, float depth, bool orthographic = true) {
        s.bp[0xF1] = fog_bits(0) | uint32_t(orthographic) << 20 | type << 21;
        const PixelResult p = run_pixel(s, with_alpha(255, depth));
        CHECK(p.ok);
        return reference::as_kept(p.color[0], false);
    };
    s.bp[0xEE] = fog_bits(1);                                       // the depth is the amount
    CHECK_EQ(left(0, 0.25f), 255);
    CHECK_EQ(left(2, 0.25f), 255 * 192 >> 8);
    CHECK_EQ(left(2, 1), 0);
    CHECK_EQ(left(4, 0.25f), 255 * 64 >> 8);                        // 1 - 2^-2
    CHECK_EQ(left(5, 0.5f), 255 * 64 >> 8);                         // 1 - 2^(-8/4)
    CHECK_EQ(left(6, 0.75f), 255 * 192 >> 8);                       // 2^-2
    CHECK_EQ(left(7, 0.5f), 255 * 192 >> 8);
    // Perspective: a / (b - z), here 0.125 / (1 - z), with b as a number of 24 bits and its exponent
    s.bp[0xEE] = fog_bits(0.125f);
    s.bp[0xEF] = 0x800000;
    s.bp[0xF0] = 1;
    CHECK_EQ(left(2, 0.5f, false), 255 * 128 >> 8);                 // z >> 1 = 0x400000: 0.125 * 2^24 / 2^22 = 0.5
    CHECK_EQ(left(2, 0.0f, false), 255 * 192 >> 8);
}

TEST_CASE(random_fog) {
    Random r(6);
    int wrong = 0, exact = 0, all = 0;
    for (int i = 0; i < 1500; ++i) {
        State s = plain_state();
        const uint32_t type = r.below(8), orthographic = r.below(2);
        s.bp[0xF1] = fog_bits(r.real(-0.5f, 1)) | orthographic << 20 | type << 21;
        s.bp[0xEE] = fog_bits(orthographic ? r.real(-1, 3) : r.real(0, 0.5f));
        const uint32_t shift = r.below(3);                          // as the console's library makes them: b between 1 and 2, times 2^-shift
        s.bp[0xF0] = shift;
        s.bp[0xEF] = 0x800000 + r.below(0x700000);
        s.bp[0xF2] = r.next() & 0xFFFFFF;
        s.bp[0xE8] = (342 + r.below(640)) | r.below(2) << 10;
        for (uint32_t n = 0; n < 5; ++n) s.bp[0xE9 + n] = (64 + r.below(400)) | (64 + r.below(400)) << 12;
        if (r.chance(40)) rgba6(s), put(s.bp[0x41], 2, 1, r.below(2));
        // the exact count and the count within one step
        Random same = r;
        wrong += reference::differences("fog", s, r, 4, reference::random_input, 1);
        Program program(make_pixel_shader(pixel_key(s)));
        PixelUniforms uniforms;
        fill(s, uniforms);
        for (int k = 0; k < 4; ++k, ++all) {
            const PixelInput in = reference::random_input(same);
            exact += reference::shows(s, reference::console_pixel(s, in, scattered), run_pixel(program, uniforms, in, scattered));
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(exact * 100 > all * 97);
    if (exact * 100 <= all * 97) std::printf("  exact: %d of %d\n", exact, all);
}

// Both numbers of the fog without a value: how the console's library turns it off, or on everywhere
TEST_CASE(fog_without_numbers) {
    State s = plain_state();
    s.bp[0xEE] = 255 << 11;
    s.bp[0xF1] = 255 << 11 | 2 << 21;
    s.bp[0xF2] = 0x0000FF;                                          // blue
    CHECK_EQ(reference::as_kept(run_pixel(s, with_alpha(255)).color[0], false), 0);
    CHECK_EQ(reference::as_kept(run_pixel(s, with_alpha(255)).color[2], false), 255);
    s.bp[0xF1] |= 1 << 19;
    s.bp[0xEE] |= 1 << 19;
    CHECK_EQ(reference::as_kept(run_pixel(s, with_alpha(255)).color[0], false), 40);
}

TEST_CASE(depth_textures) {
    Random r(7);
    int wrong = 0;
    for (int i = 0; i < 400; ++i) {
        State s = plain_state();
        reference::random_sizes(r, s);
        reference::random_stages(r, s, 1 + r.below(3), 1 + r.below(8));
        put(s.bp[0x28], 6, 1, r.chance(80));
        s.bp[0xF4] = r.chance(50) ? 0 : r.next() & 0xFFFFFF;
        const uint32_t operation = r.below(4);
        s.bp[0xF5] = r.below(4) | operation << 2;
        const bool test = r.chance(80), early = r.chance(30);
        s.bp[0x40] = uint32_t(test) | 3 << 1 | r.below(2) << 4;
        s.bp[0x43] = uint32_t(early) << 6;
        Program program(make_pixel_shader(pixel_key(s)));
        PixelUniforms uniforms;
        fill(s, uniforms);
        const bool written = operation && test && !early;
        CHECK_EQ(program.shader.writes_depth, written);
        CHECK_EQ(has_mode(program.shader.spirv, 12), written);      // DepthReplacing
        for (int k = 0; k < 3; ++k) {
            const PixelInput in = reference::random_input(r);
            const reference::Pixel want = reference::console_pixel(s, in, scattered);
            const PixelResult got = run_pixel(program, uniforms, in, scattered);
            wrong += !reference::shows(s, want, got) || (written ? double(got.depth) * 16777216.0 != double(want.z) : got.depth != -1);
        }
    }
    CHECK_EQ(wrong, 0);

    State s = plain_state();                                        // by hand: 24 bits of a texel and a bias, instead of the depth and added to it
    s.bp[0x00] = 1;
    s.bp[0x28] = 1 << 6;
    s.bp[0xF4] = 0x10;
    s.bp[0xF5] = 2 | 2 << 2;
    const auto texel = [](uint32_t, int, int) -> Bytes { return {0x12, 0x34, 0x56, 0x78}; };
    CHECK_EQ(run_pixel(s, with_alpha(255, 0.5f), texel).depth * 16777216.0f, float(0x123466));
    s.bp[0xF5] = 2 | 1 << 2;
    CHECK_EQ(run_pixel(s, with_alpha(255, 0.5f), texel).depth * 16777216.0f, float(0x923466));
    s.bp[0xF5] = 1 | 2 << 2;
    CHECK_EQ(run_pixel(s, with_alpha(255, 0.5f), texel).depth * 16777216.0f, float(0x7822));
    s.bp[0xF5] = 0 | 2 << 2;
    CHECK_EQ(run_pixel(s, with_alpha(255, 0.5f), texel).depth * 16777216.0f, float(0x88));
}

TEST_CASE(depth_before_the_alpha_test) {
    State s = plain_state();
    s.bp[0xF3] = 128 | 4 << 16 | 7 << 19;
    CHECK(!has_mode(make_pixel_shader(pixel_key(s)).spirv, 9));     // EarlyFragmentTests
    s.bp[0x43] = 1 << 6;
    CHECK(has_mode(make_pixel_shader(pixel_key(s)).spirv, 9));
    s.bp[0xF3] = 7 << 16 | 7 << 19;                                 // nothing is thrown away: any order does
    CHECK(!has_mode(make_pixel_shader(pixel_key(s)).spirv, 9));
}

TEST_CASE(six_bits_and_dither) {
    Random r(8);
    int wrong = 0;
    for (int i = 0; i < 40; ++i) {
        State s = plain_state();
        rgba6(s);
        put(s.bp[0x41], 2, 1, uint32_t(i) & 1);
        wrong += reference::differences("dither", s, r, 50, reference::random_input);
    }
    CHECK_EQ(wrong, 0);
    State s = plain_state();
    rgba6(s);
    put(s.bp[0x41], 2, 1, 1);
    PixelInput in = with_alpha(255);
    int steps = 0;                                                  // 42 = 10.5 of six bits: one half of the pixels has 10, the other 11
    in.color[0][0] = 42.0f / 255;
    for (int p = 0; p < 4; ++p) {
        in.place[0] = float(p & 1) + 0.5f, in.place[1] = float(p >> 1) + 0.5f;
        steps += reference::as_kept(run_pixel(s, in).color[0], true);
    }
    CHECK_EQ(steps, 42);
}

TEST_CASE(the_alpha_that_is_written) {
    State s = plain_state();
    s.bp[0x42] = 0x80 | 1 << 8;
    PixelResult p = run_pixel(s, with_alpha(200));                  // RGB8: the frame buffer has no alpha
    CHECK(!p.has_second);
    CHECK_EQ(reference::as_kept(p.color[3], false), 200);
    rgba6(s);
    p = run_pixel(s, with_alpha(200));                              // nothing blends by it
    CHECK(!p.has_second);
    CHECK_EQ(reference::as_kept(p.color[3], true), 0x20);
    s.bp[0x41] |= 1 | 5 << 5 | 4 << 8;                              // source alpha, 1 - source alpha
    p = run_pixel(s, with_alpha(200));
    CHECK(p.has_second);
    CHECK_EQ(reference::as_kept(p.color[3], true), 0x20);
    CHECK_EQ(reference::as_kept(p.second[3], false), 200);
    s.bp[0x41] &= ~(1u << 4);                                       // alpha is not written: the ordinary one blends
    p = run_pixel(s, with_alpha(200));
    CHECK(!p.has_second);
    CHECK_EQ(reference::as_kept(p.color[3], true), 200 >> 2);
}

TEST_MAIN_BEGIN
    RUN(alpha_tests);
    RUN(an_alpha_of_one_blends_as_none);
    RUN(fog_by_hand);
    RUN(random_fog);
    RUN(fog_without_numbers);
    RUN(depth_textures);
    RUN(depth_before_the_alpha_test);
    RUN(six_bits_and_dither);
    RUN(the_alpha_that_is_written);
TEST_MAIN_END
