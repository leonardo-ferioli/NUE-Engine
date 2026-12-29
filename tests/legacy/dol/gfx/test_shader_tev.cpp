// TEV: the shader made for a set of registers against the reference that reads the same registers, over random stages; and a few results worked out by hand.
#include "test_shader_reference.hpp"

using namespace kit;

namespace {

uint32_t color_env(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t bias, uint32_t op, uint32_t clamp, uint32_t scale, uint32_t target = 0) {
    return d | c << 4 | b << 8 | a << 12 | bias << 16 | op << 18 | clamp << 19 | scale << 20 | target << 22;
}
uint32_t alpha_env(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t bias, uint32_t op, uint32_t clamp, uint32_t scale, uint32_t target = 0) {
    return d << 4 | c << 7 | b << 10 | a << 13 | bias << 16 | op << 18 | clamp << 19 | scale << 20 | target << 22;
}
void set_register(State& s, uint32_t n, int r, int g, int b, int a) {       // 0 the previous result, 1-3 the registers 0-2
    s.tev_registers[2 * n] = (uint32_t(r) & 2047) | (uint32_t(a) & 2047) << 12;
    s.tev_registers[2 * n + 1] = (uint32_t(b) & 2047) | (uint32_t(g) & 2047) << 12;
}
int red(const State& s) {
    const PixelResult p = run_pixel(s, {});
    CHECK(p.ok);
    return reference::as_kept(p.color[0], false);
}

}  // namespace

// 100 and 200 mixed by 128, which counts as 129/256
TEST_CASE(a_stage_by_hand) {
    State s = plain_state();
    set_register(s, 1, 100, 0, 0, 0);
    set_register(s, 2, 200, 0, 0, 0);
    set_register(s, 3, 128, 0, 0, 0);
    const auto with = [&](uint32_t d, uint32_t bias, uint32_t op, uint32_t clamp, uint32_t scale) { s.bp[0xC0] = color_env(2, 4, 6, d, bias, op, clamp, scale); return red(s); };
    CHECK_EQ(with(15, 0, 0, 1, 0), 150);                            // 150.39
    CHECK_EQ(with(15, 0, 0, 1, 1), 255);
    CHECK_EQ(with(15, 0, 0, 0, 1), 301 & 255);                      // 300.78, rounded after the doubling
    CHECK_EQ(with(15, 0, 0, 0, 2), 602 & 255);
    CHECK_EQ(with(15, 0, 0, 1, 3), 75);
    CHECK_EQ(with(15, 1, 0, 1, 0), 255);                            // 278
    CHECK_EQ(with(15, 2, 0, 1, 0), 22);
    CHECK_EQ(with(12, 0, 1, 1, 0), 105);                            // 255 - 150
    CHECK_EQ(with(15, 0, 1, 1, 0), 0);
    CHECK_EQ(with(15, 0, 1, 0, 0), -150 & 255);
    CHECK_EQ(with(2, 0, 0, 1, 0), 250);
    set_register(s, 3, 255, 0, 0, 0);                               // all of b
    CHECK_EQ(with(15, 0, 0, 1, 0), 200);
    set_register(s, 3, 0, 0, 0, 0);
    CHECK_EQ(with(15, 0, 0, 1, 0), 100);
    set_register(s, 1, -1, 0, 0, 0);                                // a, b and c have eight bits: -1 is 255
    CHECK_EQ(with(15, 0, 0, 1, 0), 255);
    CHECK_EQ(with(2, 0, 1, 0, 0), -256 & 255);                      // d keeps its sign: -1 - 255
}

TEST_CASE(comparisons_by_hand) {
    State s = plain_state();
    set_register(s, 1, 10, 20, 30, 40);
    set_register(s, 2, 9, 21, 30, 40);
    set_register(s, 3, 77, 77, 77, 77);
    const auto with = [&](uint32_t op, uint32_t scale) {
        s.bp[0xC0] = color_env(2, 4, 6, 15, 3, op, 1, scale);
        const PixelResult p = run_pixel(s, {});
        return reference::as_kept(p.color[0], false) * 1000000 + reference::as_kept(p.color[1], false) * 1000 + reference::as_kept(p.color[2], false);
    };
    CHECK_EQ(with(0, 0), 77077077);                                 // red: 10 > 9
    CHECK_EQ(with(1, 0), 0);
    CHECK_EQ(with(0, 1), 0);                                        // green above red: 20,10 > 21,9 is false
    CHECK_EQ(with(0, 2), 0);                                        // blue on top is the same, then the green decides
    CHECK_EQ(with(0, 3), 77000000);                                 // each for itself
    CHECK_EQ(with(1, 3), 77);
    // Alpha compares the colour half's a and b, unless it compares alphas
    s.bp[0xC1] = alpha_env(1, 2, 3, 7, 3, 0, 1, 0);
    CHECK_EQ(reference::as_kept(run_pixel(s, {}).color[3], false), 77);
    s.bp[0xC1] = alpha_env(1, 2, 3, 7, 3, 0, 1, 3);
    CHECK_EQ(reference::as_kept(run_pixel(s, {}).color[3], false), 0);
}

TEST_CASE(constants_by_hand) {
    State s = plain_state();
    s.bp[0xC0] = color_env(15, 15, 15, 14, 0, 0, 1, 0);
    s.bp[0xC1] = alpha_env(7, 7, 7, 6, 0, 0, 1, 0);
    for (uint32_t k = 0; k < 4; ++k) {                              // constant k: 10k + 11, + 12, + 13, + 14
        s.tev_constants[2 * k] = (10 * k + 11) | (10 * k + 14) << 12;
        s.tev_constants[2 * k + 1] = (10 * k + 13) | (10 * k + 12) << 12;
    }
    constexpr int kEighths[8] = {255, 223, 191, 159, 128, 96, 64, 32};
    for (uint32_t select = 0; select < 32; ++select) {
        put(s.bp[0xF6], 4, 5, select);
        put(s.bp[0xF6], 9, 5, select);
        const PixelResult p = run_pixel(s, {});
        const int k = int(select & 3);
        int want[4];
        for (int i = 0; i < 4; ++i) want[i] = select < 8 ? kEighths[select] : select < 12 ? 0 : select < 16 ? (i == 3 ? 0 : 10 * k + 11 + i) : 10 * k + 11 + int(select / 4 - 4);
        for (size_t i = 0; i < 4; ++i) CHECK_EQ(reference::as_kept(p.color[i], false), want[i]);
    }
}

// Every arithmetic set-up with the numbers where rounding, clamping and signs show
TEST_CASE(every_mode_at_the_edges) {
    Random r(1);
    constexpr int kEdges[] = {0, 1, 127, 128, 129, 254, 255, -1, -128, -1024, 1023, 256};
    const auto any = [&] { return r.chance(60) ? kEdges[r.below(12)] : int(r.below(2048)) - 1024; };
    int wrong = 0;
    for (uint32_t mode = 0; mode < 64; ++mode) {
        State s = plain_state();
        s.bp[0xC0] = color_env(2, 4, 6, 0, mode & 3, mode >> 2 & 1, mode >> 3 & 1, mode >> 4 & 3);
        s.bp[0xC1] = alpha_env(1, 2, 3, 0, mode & 3, mode >> 2 & 1, mode >> 3 & 1, mode >> 4 & 3);
        Program program(make_pixel_shader(pixel_key(s)));
        for (int i = 0; i < 200; ++i) {
            for (uint32_t n = 0; n < 4; ++n) set_register(s, n, any(), any(), any(), any());
            PixelUniforms uniforms;
            fill(s, uniforms);
            const reference::Pixel want = reference::console_pixel(s, {}, scattered);
            const PixelResult got = run_pixel(program, uniforms, {}, scattered);
            if (reference::shows(s, want, got)) continue;
            if (wrong++ < 3) reference::tell("mode", s, want, got);
        }
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(random_stages) {
    Random r(2);
    int wrong = 0;
    for (int i = 0; i < 3000; ++i) {
        State s = plain_state();
        reference::random_sizes(r, s);
        reference::random_stages(r, s, 1 + r.below(r.chance(90) ? 4 : 8), r.below(9));
        wrong += reference::differences("stages", s, r, 3, reference::random_input);
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(sixteen_stages) {
    Random r(3);
    int wrong = 0;
    for (int i = 0; i < 150; ++i) {
        State s = plain_state();
        reference::random_sizes(r, s);
        reference::random_stages(r, s, 16, 8);
        wrong += reference::differences("sixteen", s, r, 3, reference::random_input);
    }
    CHECK_EQ(wrong, 0);
}

// The picture that every untextured game starts with
TEST_CASE(a_lit_colour_goes_through) {
    PixelInput in;
    in.color[0][0] = 1, in.color[0][1] = 100.0f / 255, in.color[0][2] = 0.5f, in.color[0][3] = 10.0f / 255;
    const PixelResult p = run_pixel(plain_state(), in);
    CHECK(p.ok && !p.gone && !p.has_second && p.depth == -1);
    CHECK_EQ(reference::as_kept(p.color[0], false), 255);
    CHECK_EQ(reference::as_kept(p.color[1], false), 100);
    CHECK_EQ(reference::as_kept(p.color[2], false), 128);
    CHECK_EQ(reference::as_kept(p.color[3], false), 10);
}

TEST_MAIN_BEGIN
    RUN(a_stage_by_hand);
    RUN(comparisons_by_hand);
    RUN(constants_by_hand);
    RUN(every_mode_at_the_edges);
    RUN(random_stages);
    RUN(sixteen_stages);
    RUN(a_lit_colour_goes_through);
TEST_MAIN_END
