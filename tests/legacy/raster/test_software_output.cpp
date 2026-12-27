// What happens to a pixel after its program: depth, stencil, blending, and how each format keeps it. The expected values are the formulas of types.hpp and device.hpp, calculated here in doubles.
#include "software_support.hpp"

#include <algorithm>

using namespace raster_test;

static const BlendFactor kFactors[] = {BlendFactor::zero, BlendFactor::one, BlendFactor::src_color, BlendFactor::inv_src_color, BlendFactor::src_alpha, BlendFactor::inv_src_alpha,
                                       BlendFactor::dst_alpha, BlendFactor::inv_dst_alpha, BlendFactor::dst_color, BlendFactor::inv_dst_color, BlendFactor::constant, BlendFactor::inv_constant};

static double factor(BlendFactor f, int channel, const double* source, const double* kept, const double* constant) {
    const double of[] = {0, 1, source[channel], 1 - source[channel], source[3], 1 - source[3], kept[3], 1 - kept[3], kept[channel], 1 - kept[channel], constant[channel], 1 - constant[channel]};
    return of[int(f)];
}
static double combined(BlendOp op, double source, double source_factor, double kept, double kept_factor) {
    const double s = source * source_factor, k = kept * kept_factor;
    const double of[] = {s + k, s - k, k - s, std::min(source, kept), std::max(source, kept)};
    return std::min(std::max(of[int(op)], 0.0), 1.0);
}

TEST_CASE(blending_by_hand) {
    // The usual one: 200 over 40 with an alpha of 51 / 255 = 1/5: 200 / 5 + 40 * 4 / 5 = 72.
    Canvas c(2, 2);
    c.clear({40 / 255.0f, 40 / 255.0f, 40 / 255.0f, 1});
    DrawDesc d;
    d.blend.enable = true;
    d.blend.src = BlendFactor::src_alpha;
    d.blend.dst = BlendFactor::inv_src_alpha;
    d.blend.src_alpha = BlendFactor::zero;
    d.blend.dst_alpha = BlendFactor::one;
    c.draw(d, c.rectangle_of(200, 40, 0, 51));
    CHECK(c.pixel(1, 1) == (Rgba{72, 40, 32, 255}));
    // Sums end at 255, differences at 0.
    d.blend.src = d.blend.dst = BlendFactor::one;
    c.draw(d, c.rectangle_of(200, 10, 0, 0));
    CHECK(c.pixel(0, 0) == (Rgba{255, 50, 32, 255}));
    d.blend.op = BlendOp::reverse_subtract;
    c.draw(d, c.rectangle_of(5, 60, 32, 0));
    CHECK(c.pixel(0, 0) == (Rgba{250, 0, 0, 255}));
}

TEST_CASE(every_factor) {
    const int source[4] = {200, 100, 50, 128}, kept[4] = {60, 120, 180, 64};
    const Float4 constant{0.25f, 0.5f, 0.75f, 0.4f};
    const double k[4] = {0.25, 0.5, 0.75, 0.4};
    double s[4], d[4];
    for (int n = 0; n < 4; ++n) s[n] = source[n] / 255.0, d[n] = kept[n] / 255.0;
    Canvas c(1, 1);
    const std::vector<Vertex> v = c.rectangle_of(200, 100, 50, 128);
    for (BlendFactor of_source : kFactors) {
        for (BlendFactor of_kept : kFactors) {
            for (BlendOp op : {BlendOp::add, BlendOp::subtract, BlendOp::reverse_subtract, BlendOp::min, BlendOp::max}) {
                DrawDesc draw;
                draw.blend.enable = true;
                draw.blend.src = of_source;
                draw.blend.dst = of_kept;
                draw.blend.src_alpha = of_kept;                       // others for alpha, to see that they are kept apart
                draw.blend.dst_alpha = of_source;
                draw.blend.op = op;
                draw.blend.op_alpha = op == BlendOp::add ? BlendOp::max : BlendOp::add;
                draw.blend.constant = constant;
                c.clear({60 / 255.0f, 120 / 255.0f, 180 / 255.0f, 64 / 255.0f});
                c.draw(draw, v);
                const Rgba got = c.pixel(0, 0);
                const int channels[4] = {got.r, got.g, got.b, got.a};
                for (int n = 0; n < 4; ++n) {
                    const double expected = n < 3 ? combined(op, s[n], factor(of_source, n, s, d, k), d[n], factor(of_kept, n, s, d, k))
                                                  : combined(draw.blend.op_alpha, s[3], factor(of_kept, 3, s, d, k), d[3], factor(of_source, 3, s, d, k));
                    CHECK_NEAR(channels[n], expected * 255, 0.501);
                }
            }
        }
    }
}

TEST_CASE(write_mask) {
    for (Format format : {Format::rgba8, Format::rgb5a1, Format::rgba16f}) {
        for (unsigned mask = 0; mask < 16; ++mask) {
            Canvas c(1, 1, format);
            DrawDesc d;
            d.blend.write_mask = uint8_t(mask);
            c.draw(d, c.rectangle_of(255, 255, 255, 255));
            const std::vector<uint8_t> got = c.bytes(c.color, format);
            for (unsigned channel = 0; channel < 4; ++channel) {
                int value = 0, full = 0;
                if (format == Format::rgba8) value = got[channel], full = 255;
                else if (format == Format::rgb5a1) value = (got[0] | got[1] << 8) >> (5 * channel) & (channel == 3 ? 1 : 31), full = channel == 3 ? 1 : 31;
                else value = got[channel * 2] | got[channel * 2 + 1] << 8, full = 0x3C00;                                     // 1 in half precision
                CHECK_EQ(value, (mask >> channel & 1) ? full : 0);
            }
        }
    }
}

TEST_CASE(formats) {
    auto draw = [](Canvas& c, Float4 color) {
        ProgramBuilder b;
        b.output(b.value(color.x, color.y, color.z, color.w));
        DrawDesc d;
        d.program = c.program(b, "color");
        c.draw(d, c.rectangle(0, 0, 1, 1));
        return c.bytes(c.color, c.format);
    };
    {
        Canvas c(1, 1);
        const std::vector<uint8_t> got = draw(c, {0.1f, -2, 7, 0.499f});                         // 25.5 goes up; what is out of 0 to 1 is cut; 127.2
        CHECK_EQ(int(got[0]), 26);
        CHECK_EQ(int(got[1]), 0);
        CHECK_EQ(int(got[2]), 255);
        CHECK_EQ(int(got[3]), 127);
    }
    {
        Canvas c(1, 1, Format::rgb5a1);
        const std::vector<uint8_t> got = draw(c, {3 / 31.0f, 17.4f / 31, 1, 0.5f});
        CHECK_EQ(got[0] | got[1] << 8, 3 | 17 << 5 | 31 << 10 | 1 << 15);
        const std::vector<uint8_t> clear = draw(c, {0, 0, 0, 0.49f});
        CHECK_EQ(clear[0] | clear[1] << 8, 0);
    }
    {
        Canvas c(1, 1, Format::r8);
        CHECK_EQ(int(draw(c, {0.2f, 1, 1, 1})[0]), 51);
    }
    {
        Canvas c(1, 1, Format::r16);
        const std::vector<uint8_t> got = draw(c, {4660 / 65535.0f, 1, 1, 1});
        CHECK_EQ(got[0] | got[1] << 8, 4660);
    }
    {
        Canvas c(1, 1, Format::rgba16f);                                                        // nothing is cut
        const std::vector<uint8_t> got = draw(c, {2.5f, -0.75f, 1e6f, 1 / 1024.0f});
        uint16_t half[4];
        std::memcpy(half, got.data(), 8);
        CHECK(half_value(half[0]) == 2.5);
        CHECK(half_value(half[1]) == -0.75);
        CHECK_EQ(half[2], 0x7C00);                                                              // more than half precision holds: infinity
        CHECK(half_value(half[3]) == 1 / 1024.0);
    }
}

TEST_CASE(blending_above_one) {
    Canvas c(1, 1, Format::rgba16f);
    c.clear({3, 0.5f, 0, 0});
    ProgramBuilder b;
    b.output(b.value(2, -1, 0, 4));
    DrawDesc d;
    d.program = c.program(b, "color");
    d.blend.enable = true;
    d.blend.src = BlendFactor::src_alpha;
    d.blend.dst = BlendFactor::one;
    c.draw(d, c.rectangle(0, 0, 1, 1));
    uint16_t half[4];
    std::memcpy(half, c.bytes(c.color, Format::rgba16f).data(), 8);
    CHECK(half_value(half[0]) == 11);                                                           // 2 * 4 + 3
    CHECK(half_value(half[1]) == -3.5);
}

TEST_CASE(depth_test) {
    const Compare all[] = {Compare::never, Compare::less, Compare::equal, Compare::less_equal, Compare::greater, Compare::not_equal, Compare::greater_equal, Compare::always};
    const float incoming[3] = {0.25f, 0.5f, 0.75f};
    const bool passes[8][3] = {{false, false, false}, {true, false, false}, {false, true, false}, {true, true, false}, {false, false, true}, {true, false, true}, {false, true, true}, {true, true, true}};
    Canvas c(1, 1);
    for (int how = 0; how < 8; ++how) {
        for (int n = 0; n < 3; ++n) {
            for (bool write : {false, true}) {
                c.clear({}, 0.5f);
                DrawDesc d;
                d.depth.test = true;
                d.depth.write = write;
                d.depth.compare = all[how];
                c.draw(d, c.rectangle_of(255, 0, 0, 0, incoming[n]));
                CHECK_EQ(c.pixel(0, 0).r, passes[how][n] ? 255 : 0);
                // 24 bits: 0.25 * 16777215 = 4194303.75, 0.5: 8388607.5, 0.75: 12582911.25, to the nearest and a half upwards.
                const uint32_t kept = passes[how][n] && write ? (n == 0 ? 4194304u : n == 1 ? 8388608u : 12582911u) : 8388608u;
                CHECK_EQ(c.depth_word(0, 0), kept);
            }
        }
    }
    // Written without a test: what a console calls "always" may come either way.
    c.clear({}, 0);
    DrawDesc d;
    d.depth.write = true;
    c.draw(d, c.rectangle_of(255, 0, 0, 0, 1));
    CHECK_EQ(c.depth_word(0, 0), 0xFFFFFFu);
}

TEST_CASE(depth_keeps_24_bits) {
    // Whole depths of 24 bits, as a layer gives them (n / 0xFFFFFF), come back as they were.
    Canvas c(1, 1);
    Random random;
    for (int round = 0; round < 200; ++round) {
        const uint32_t depth = round < 4 ? 0xFFFFFFu - uint32_t(round) : round < 8 ? uint32_t(round - 4) : random.next() >> 8;
        DrawDesc d;
        d.depth.write = true;
        c.draw(d, c.rectangle_of(0, 0, 0, 0, float(double(depth) / 0xFFFFFF)));
        CHECK_EQ(c.depth_word(0, 0), depth);
    }
}

TEST_CASE(depth_bias) {
    Canvas c(2, 2);
    DrawDesc d;
    d.depth.test = d.depth.write = true;
    d.depth.compare = Compare::less;
    c.draw(d, c.rectangle_of(10, 0, 0, 0, 0.5f));
    c.draw(d, c.rectangle_of(20, 0, 0, 0, 0.5f));                    // not less than itself
    CHECK_EQ(c.pixel(1, 1).r, 10);
    d.depth.bias = -1.0f / 1048576;                                  // sixteen steps nearer
    c.draw(d, c.rectangle_of(30, 0, 0, 0, 0.5f));
    CHECK_EQ(c.pixel(1, 1).r, 30);
    CHECK_EQ(c.depth_word(1, 1), 8388592u);                          // (1/2 - 1/1048576) * 16777215 = 8388591.500001
    d.depth.bias = 1.0f / 1048576;
    c.draw(d, c.rectangle_of(40, 0, 0, 0, 0.5f));
    CHECK_EQ(c.pixel(1, 1).r, 30);
    // It never leads out of 0 to 1.
    d.depth.compare = Compare::always;
    d.depth.bias = 0.75f;
    c.draw(d, c.rectangle_of(50, 0, 0, 0, 0.5f));
    CHECK_EQ(c.depth_word(0, 0), 0xFFFFFFu);
    d.depth.bias = -0.75f;
    c.draw(d, c.rectangle_of(50, 0, 0, 0, 0.5f));
    CHECK_EQ(c.depth_word(0, 0), 0u);
    // The program sees the biased depth; what it writes itself is not biased again.
    ProgramBuilder b;
    b.output(b.color0());
    b.output_depth(ProgramBuilder::blue(b.position()));
    d.program = c.program(b, "its own depth");
    d.depth.bias = 0.25f;
    c.draw(d, c.rectangle_of(60, 0, 0, 0, 0.5f));
    CHECK_EQ(c.depth_word(0, 0), 12582911u);
}

TEST_CASE(stencil) {
    // The table of the six operations on 5 with a reference of 9, and at both ends.
    struct Row { StencilOp op; int from, to; };
    const Row rows[] = {{StencilOp::keep, 5, 5}, {StencilOp::zero, 5, 0}, {StencilOp::replace, 5, 9}, {StencilOp::increment, 5, 6}, {StencilOp::decrement, 5, 4}, {StencilOp::invert, 5, 250},
                        {StencilOp::increment, 255, 255}, {StencilOp::decrement, 0, 0}};
    Canvas c(1, 1);
    for (const Row& row : rows) {
        for (int where = 0; where < 3; ++where) {                    // which of the three operations it is: the stencil test fails, the depth test fails, both pass
            c.clear({}, 0.5f, uint8_t(row.from));
            DrawDesc d;
            d.depth.stencil = true;
            d.depth.stencil_reference = 9;
            d.depth.stencil_compare = where == 0 ? Compare::never : Compare::always;
            d.depth.test = d.depth.write = true;
            d.depth.compare = Compare::less;
            d.depth.stencil_fail = d.depth.stencil_depth_fail = d.depth.stencil_pass = row.op == StencilOp::zero ? StencilOp::keep : StencilOp::zero;
            (where == 0 ? d.depth.stencil_fail : where == 1 ? d.depth.stencil_depth_fail : d.depth.stencil_pass) = row.op;
            c.draw(d, c.rectangle_of(255, 0, 0, 0, where == 1 ? 0.75f : 0.25f));
            const uint32_t word = c.depth_word(0, 0);
            CHECK_EQ(int(word >> 24), row.to);
            CHECK_EQ(word & 0xFFFFFF, where == 2 ? 4194304u : 8388608u);
            CHECK_EQ(c.pixel(0, 0).r, where == 2 ? 255 : 0);
        }
    }
}

TEST_CASE(stencil_compare_and_masks) {
    Canvas c(1, 1);
    // Reference on the left: 3 < 5 passes "less".
    const Compare all[] = {Compare::less, Compare::equal, Compare::greater};
    for (int reference : {3, 5, 7}) {
        for (int how = 0; how < 3; ++how) {
            c.clear({}, 1, 5);
            DrawDesc d;
            d.depth.stencil = true;
            d.depth.stencil_reference = uint8_t(reference);
            d.depth.stencil_compare = all[how];
            c.draw(d, c.rectangle_of(255, 0, 0, 0));
            CHECK_EQ(c.pixel(0, 0).r, (how == 0 ? reference < 5 : how == 1 ? reference == 5 : reference > 5) ? 255 : 0);
        }
    }
    // The read mask is for both sides, the write mask lets only its bits change.
    c.clear({}, 1, 0xA5);
    DrawDesc d;
    d.depth.stencil = true;
    d.depth.stencil_reference = 0x35;
    d.depth.stencil_read_mask = 0x0F;
    d.depth.stencil_write_mask = 0xF0;
    d.depth.stencil_compare = Compare::equal;
    d.depth.stencil_pass = StencilOp::replace;
    c.draw(d, c.rectangle_of(255, 0, 0, 0));
    CHECK_EQ(c.pixel(0, 0).r, 255);
    CHECK_EQ(c.depth_word(0, 0) >> 24, 0x35u);
    d.depth.stencil_write_mask = 0x81;
    d.depth.stencil_pass = StencilOp::invert;
    c.draw(d, c.rectangle_of(255, 0, 0, 0));
    CHECK_EQ(c.depth_word(0, 0) >> 24, 0xB4u);
}

TEST_CASE(discarded_pixels_leave_nothing) {
    // Half of the picture is discarded: neither colour, depth nor stencil change there, also when the tests would have passed.
    Canvas c(4, 1);
    ProgramBuilder b;
    b.discard(b.less(b.position(), b.value(2)));
    b.output(b.color0());
    DrawDesc d;
    d.program = c.program(b, "discard");
    d.depth.test = d.depth.write = d.depth.stencil = true;
    d.depth.stencil_pass = StencilOp::increment;
    c.draw(d, c.rectangle_of(255, 0, 0, 0, 0));
    CHECK(c.reds() == (std::vector<int>{0, 0, 255, 255}));
    CHECK_EQ(c.depth_word(1, 0), 0x00FFFFFFu);
    CHECK_EQ(c.depth_word(2, 0), 0x01000000u);
}

TEST_CASE(passes) {
    // What a pass finds: kept, cleared, for colour, depth and stencil by themselves.
    Canvas c(2, 1);
    c.clear({1, 0, 0, 1}, 0.5f, 7);
    PassDesc pass;
    pass.color = c.color;
    pass.depth = c.depth;
    pass.stencil_load = Load::clear;
    pass.clear_stencil = 9;
    c.device.begin_pass(pass);
    c.device.end_pass();
    CHECK(c.pixel(1, 0) == (Rgba{255, 0, 0, 255}));
    CHECK_EQ(c.depth_word(1, 0), 0x09800000u);
    pass.stencil_load = Load::keep;
    pass.depth_load = Load::clear;
    pass.clear_depth = 1;
    c.device.begin_pass(pass);
    c.device.end_pass();
    CHECK_EQ(c.depth_word(0, 0), 0x09FFFFFFu);
    // A pass with only a depth buffer, and one with only colour: the tests of depth and stencil are then not there.
    pass.color = {};
    pass.depth_load = Load::keep;
    c.device.begin_pass(pass);
    DrawDesc d;
    d.program = c.plain;
    const std::vector<Vertex> v = c.rectangle_of(0, 255, 0, 255, 0.25f);
    d.vertices = v;
    d.depth.test = d.depth.write = true;
    c.device.draw(d);
    c.device.end_pass();
    CHECK_EQ(c.depth_word(0, 0), 0x09400000u);
    pass.color = c.color;
    pass.depth = {};
    c.device.begin_pass(pass);
    d.depth.compare = Compare::never;
    c.device.draw(d);
    c.device.end_pass();
    CHECK(c.pixel(1, 0) == (Rgba{0, 255, 0, 255}));
}

TEST_MAIN_BEGIN
RUN(blending_by_hand);
RUN(every_factor);
RUN(write_mask);
RUN(formats);
RUN(blending_above_one);
RUN(depth_test);
RUN(depth_keeps_24_bits);
RUN(depth_bias);
RUN(stencil);
RUN(stencil_compare_and_masks);
RUN(discarded_pixels_leave_nothing);
RUN(passes);
TEST_MAIN_END
