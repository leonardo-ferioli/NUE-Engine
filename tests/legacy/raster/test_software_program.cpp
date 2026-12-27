// What the operations of a pixel program give, each against its definition; what a program reads; and programs like those that the consoles' layers make.
#include "software_support.hpp"

#include "software/numbers.hpp"

#include <algorithm>
#include <functional>

using namespace raster_test;
using B = ProgramBuilder;

// Draws one pixel with the program and gives back its colour in half precision.
struct Result { double v[4]; };
static Result result_of(Canvas& c, B& b, const std::vector<Float4>& constants = {}) {
    DrawDesc d;
    d.program = c.program(b, "one");
    d.constants = constants;
    c.draw(d, c.rectangle(0, 0, 1, 1));
    uint16_t half[4];
    std::memcpy(half, c.bytes(c.color, Format::rgba16f).data(), 8);
    return {{half_value(half[0]), half_value(half[1]), half_value(half[2]), half_value(half[3])}};
}
// Equal to within what half precision can say.
static bool same(double got, double expected) {
    if (std::isnan(expected)) return std::isnan(got);
    if (std::fabs(expected) >= 65520) return got == (expected > 0 ? INFINITY : -INFINITY);          // more than half precision holds
    return std::fabs(got - expected) <= std::fabs(expected) / 2000 + 1.0 / 16777216;
}

TEST_CASE(operations) {
    struct Case { const char* name; std::function<B::Value(B&, B::Value, B::Value, B::Value)> make; std::function<double(double, double, double)> means; };
    const Case cases[] = {
        {"mov", [](B& b, B::Value x, B::Value, B::Value) { return b.mov(x); }, [](double x, double, double) { return x; }},
        {"add", [](B& b, B::Value x, B::Value y, B::Value) { return b.add(x, y); }, [](double x, double y, double) { return x + y; }},
        {"sub", [](B& b, B::Value x, B::Value y, B::Value) { return b.sub(x, y); }, [](double x, double y, double) { return x - y; }},
        {"mul", [](B& b, B::Value x, B::Value y, B::Value) { return b.mul(x, y); }, [](double x, double y, double) { return x * y; }},
        {"mad", [](B& b, B::Value x, B::Value y, B::Value z) { return b.mad(x, y, z); }, [](double x, double y, double z) { return x * y + z; }},
        {"div", [](B& b, B::Value x, B::Value y, B::Value) { return b.div(x, y); }, [](double x, double y, double) { return x / y; }},
        {"min", [](B& b, B::Value x, B::Value y, B::Value) { return b.min(x, y); }, [](double x, double y, double) { return std::min(x, y); }},
        {"max", [](B& b, B::Value x, B::Value y, B::Value) { return b.max(x, y); }, [](double x, double y, double) { return std::max(x, y); }},
        {"floor", [](B& b, B::Value x, B::Value, B::Value) { return b.floor(x); }, [](double x, double, double) { return std::floor(x); }},
        {"fract", [](B& b, B::Value x, B::Value, B::Value) { return b.fract(x); }, [](double x, double, double) { return x - std::floor(x); }},
        {"round", [](B& b, B::Value x, B::Value, B::Value) { return b.round(x); }, [](double x, double, double) { return 2 * std::floor(x / 2) + (x - 2 * std::floor(x / 2) <= 0.5 ? 0 : x - 2 * std::floor(x / 2) < 1.5 ? 1 : 2); }},
        {"sqrt", [](B& b, B::Value x, B::Value, B::Value) { return b.sqrt(b.abs(x)); }, [](double x, double, double) { return std::sqrt(std::fabs(x)); }},
        {"exp2", [](B& b, B::Value x, B::Value, B::Value) { return b.exp2(x); }, [](double x, double, double) { return std::pow(2, x); }},
        {"log2", [](B& b, B::Value x, B::Value, B::Value) { return b.log2(b.abs(x)); }, [](double x, double, double) { return std::log(std::fabs(x)) / std::log(2.0); }},
        {"less", [](B& b, B::Value x, B::Value y, B::Value) { return b.less(x, y); }, [](double x, double y, double) { return double(x < y); }},
        {"less_equal", [](B& b, B::Value x, B::Value y, B::Value) { return b.less_equal(x, y); }, [](double x, double y, double) { return double(x <= y); }},
        {"greater", [](B& b, B::Value x, B::Value y, B::Value) { return b.greater(x, y); }, [](double x, double y, double) { return double(x > y); }},
        {"greater_equal", [](B& b, B::Value x, B::Value y, B::Value) { return b.greater_equal(x, y); }, [](double x, double y, double) { return double(x >= y); }},
        {"equal", [](B& b, B::Value x, B::Value y, B::Value) { return b.equal(x, y); }, [](double x, double y, double) { return double(x == y); }},
        {"not_equal", [](B& b, B::Value x, B::Value y, B::Value) { return b.not_equal(x, y); }, [](double x, double y, double) { return double(x != y); }},
        {"select", [](B& b, B::Value x, B::Value y, B::Value z) { return b.select(x, y, z); }, [](double x, double y, double z) { return x != 0 ? y : z; }},
        {"clamp01", [](B& b, B::Value x, B::Value, B::Value) { return b.clamp01(x); }, [](double x, double, double) { return std::min(std::max(x, 0.0), 1.0); }},
        {"lerp", [](B& b, B::Value x, B::Value y, B::Value z) { return b.lerp(x, y, z); }, [](double x, double y, double z) { return x + (y - x) * z; }},
    };
    const float inf = INFINITY;
    const Float4 xs[] = {{0, 1, -1, 2.5f}, {3.5f, -2.5f, 0.375f, 100}, {-0.75f, 12, 5, 7}, {0.5f, 1.5f, -0.5f, -3.25f}, {inf, -inf, 9, 11}}, ys[] = {{1, 1, 3, -2.5f}, {-0.5f, 4, 0.375f, 0}, {8, -3, 5, 16}, {2, 2, 2, 2}, {1, 2, -4, 3}},
                 zs[] = {{4, -5, 0.5f, 1}, {0.25f, 10, 0, -1}, {2, 0.75f, -6, 3}, {0, 0, 1, 1}, {1, 1, 1, 1}};
    Canvas c(1, 1, Format::rgba16f);
    for (const Case& one : cases) {
        for (size_t n = 0; n < 5; ++n) {
            B b;
            b.output(one.make(b, b.constant(0), b.constant(1), b.constant(2)));
            const Result got = result_of(c, b, {xs[n], ys[n], zs[n]});
            const float x[4] = {xs[n].x, xs[n].y, xs[n].z, xs[n].w}, y[4] = {ys[n].x, ys[n].y, ys[n].z, ys[n].w}, z[4] = {zs[n].x, zs[n].y, zs[n].z, zs[n].w};
            for (int lane = 0; lane < 4; ++lane) {
                const double expected = one.means(x[lane], y[lane], z[lane]);
                const bool right = same(got.v[lane], expected);
                CHECK(right);
                if (!right) std::printf("  %s of %g, %g, %g: %g instead of %g\n", one.name, double(x[lane]), double(y[lane]), double(z[lane]), got.v[lane], expected);
            }
        }
    }
}

TEST_CASE(products_of_lanes) {
    Canvas c(1, 1, Format::rgba16f);
    B b;
    const auto x = b.value(1, 2, 3, 4), y = b.value(5, -6, 7, 8);
    b.output(b.join(b.dot4(x, y), b.dot3(x, y)));                                  // 5 - 12 + 21 + 32 = 46 in the colour, 14 in alpha
    const Result got = result_of(c, b);
    CHECK(got.v[0] == 46 && got.v[1] == 46 && got.v[2] == 46);
    CHECK(got.v[3] == 14);
}

TEST_CASE(lanes_signs_and_sizes) {
    Canvas c(1, 1, Format::rgba16f);
    B b;
    const auto v = b.value(1, -2, 3, -4);
    b.output(b.add(B::neg(B::abs(B::swizzle(v, 3, 1, 0, 2))), b.value(0)));         // the size first, then the sign
    const Result got = result_of(c, b);
    CHECK(got.v[0] == -4 && got.v[1] == -2 && got.v[2] == -1 && got.v[3] == -3);
}

TEST_CASE(whole_numbers) {
    Canvas c(1, 1, Format::rgba16f);
    auto lanes = [&](std::function<B::Value(B&, B::Value, B::Value)> make, Float4 x, Float4 y, Float4 expected) {
        B b;
        b.output(make(b, b.constant(0), b.constant(1)));
        const Result got = result_of(c, b, {x, y});
        CHECK(got.v[0] == expected.x && got.v[1] == expected.y && got.v[2] == expected.z && got.v[3] == expected.w);
    };
    lanes([](B& b, B::Value x, B::Value y) { return b.band(x, y); }, {1023, 0x5A5A, 12, 7}, {0x155, 0xF0, 3, 7}, {0x155, 0x50, 0, 7});
    lanes([](B& b, B::Value x, B::Value y) { return b.bor(x, y); }, {1, 2, 0x300, 0}, {2, 2, 0xFF, 0}, {3, 2, 0x3FF, 0});
    lanes([](B& b, B::Value x, B::Value y) { return b.bxor(x, y); }, {5, 255, 0x3FF, 9}, {3, 255, 0, 0}, {6, 0, 0x3FF, 9});
    lanes([](B& b, B::Value x, B::Value y) { return b.shl(x, y); }, {1, 3, 31, 5}, {10, 4, 5, 32}, {1024, 48, 992, 0});       // by 32 and more: nothing is left
    lanes([](B& b, B::Value x, B::Value y) { return b.shr(x, y); }, {0xFFFFFF, 0x8000, 7, 9}, {16, 15, 3, 40}, {255, 1, 0, 0});
    // A lane that is not whole is rounded, half to even, one below 0 is 0.
    lanes([](B& b, B::Value x, B::Value y) { return b.band(x, y); }, {6.9f, 2.5f, -8, NAN}, {255, 255, 255, 255}, {7, 2, 0, 0});
    // 24 bits stay exact.
    B b;
    b.output(b.shr(b.bxor(b.value(16777215), b.value(65536)), b.value(14)));       // 0xFEFFFF >> 14 = 0x3FB
    CHECK(result_of(c, b).v[0] == 0x3FB);
}

TEST_CASE(elementary_functions) {
    // Against the host's, which are right to the last bit or the one before: no more than one step of a float apart. That they are the same on every host is what the picture hashes of the scenes say.
    namespace sw = nue::legacy::raster::software;
    Random random;
    auto steps_apart = [](float a, double b) { return std::fabs(a - b) / std::ldexp(1.0, std::ilogb(std::max(std::fabs(b), 1e-30)) - 23); };
    double worst_exp = 0, worst_log = 0;
    for (int n = 0; n < 20000; ++n) {
        const float x = random.between(-120, 120), y = std::ldexp(random.between(0.5f, 2), int(random.next() % 200) - 100);
        worst_exp = std::max(worst_exp, steps_apart(sw::exp2_float(x), std::exp2(double(x))));
        worst_log = std::max(worst_log, steps_apart(sw::log2_float(y), std::log2(double(y))));
    }
    CHECK(worst_exp < 0.51);
    CHECK(worst_log < 0.51);
    for (int n = -149; n < 128; ++n) {
        CHECK(sw::exp2_float(float(n)) == std::ldexp(1.0f, n));
        CHECK(sw::log2_float(std::ldexp(1.0f, n)) == float(n));
    }
    CHECK(sw::exp2_float(128) == INFINITY && sw::exp2_float(-200) == 0 && std::isnan(sw::exp2_float(NAN)));
    CHECK(sw::log2_float(0) == -INFINITY && std::isnan(sw::log2_float(-1)) && sw::log2_float(INFINITY) == INFINITY);
    // Half precision there and back: every one of the 65536, and what lies between two of them.
    int wrong = 0;
    for (uint32_t bits = 0; bits < 65536; ++bits) {
        const float value = sw::from_half(uint16_t(bits));
        const double means = half_value(uint16_t(bits));
        if (std::isnan(means)) wrong += !std::isnan(value) || sw::to_half(value) != 0x7E00;
        else wrong += value != means || sw::to_half(value) != bits;
        if ((bits & 0x7FFF) >= 0x7BFF) continue;
        const float next = sw::from_half(uint16_t(bits + 1)), middle = float((double(value) + next) / 2);
        wrong += sw::to_half(middle) != bits + (bits & 1);
        wrong += sw::to_half(std::nextafter(middle, value)) != bits;
        wrong += sw::to_half(std::nextafter(middle, next)) != bits + 1;
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(reads_the_target) {
    // A negative of what is there: 51, 102, 153 become 204, 153, 102.
    Canvas c(3, 3);
    c.clear({0.2f, 0.4f, 0.6f, 1});
    B b;
    b.output(b.join(b.sub(b.value(1), b.target()), b.value(1)));
    DrawDesc d;
    d.program = c.program(b, "negative");
    c.draw(d, c.rectangle(0, 0, 3, 3));
    CHECK(c.pixel(1, 2) == (Rgba{204, 153, 102, 255}));
    CHECK(c.device.caps().read_target);
    // Primitives of one draw see what those before them left: twice the negative is the picture.
    std::vector<Vertex> twice = c.rectangle(0, 0, 3, 3);
    const std::vector<Vertex> again = twice;
    twice.insert(twice.end(), again.begin(), again.end());
    c.draw(d, twice);
    CHECK(c.pixel(1, 2) == (Rgba{204, 153, 102, 255}));
}

TEST_CASE(program_writes_depth) {
    Canvas c(4, 1);
    B b;
    b.output(b.color0());
    b.output_depth(b.mul(b.position(), b.value(0.25f)));                           // 1/8, 3/8, 5/8, 7/8 for the four pixels
    DrawDesc d;
    d.program = c.program(b, "depth");
    d.depth.test = d.depth.write = true;
    d.depth.compare = Compare::less;
    c.clear({}, 0.5f);
    c.draw(d, c.rectangle_of(255, 0, 0, 0, 0.9f));
    CHECK(c.reds() == (std::vector<int>{255, 255, 0, 0}));
    CHECK_EQ(c.depth_word(0, 0), 2097152u);                                         // 16777215 / 8 = 2097151.875
    CHECK_EQ(c.depth_word(3, 0), 8388608u);
}

// (x, y, 0, 0) of two values that hold the same in all lanes.
static B::Value pair(B& b, B::Value x, B::Value y) { return b.select(b.value(1, 1, 0, 0), b.select(b.value(1, 0, 0, 0), x, y), b.value(0)); }

TEST_CASE(indices_and_palette) {
    // What the PlayStation needs: memory of 16-bit words, four indices of 4 bits in each, the lowest first, and a palette of sixteen colours of 5 bits in the same memory. A colour of 0 is not drawn.
    Random random;
    std::vector<uint16_t> memory(64 * 32);
    for (uint16_t& word : memory) word = uint16_t(random.next());
    const uint32_t page_x = 8, page_y = 3, palette_x = 16, palette_y = 30;
    memory[palette_y * 64 + palette_x + 5] = 0;
    Canvas c(16, 16);
    c.clear({0, 0, 1, 0});
    const Texture vram = c.device.create_texture({64, 32, 1, Format::r16, false});
    c.device.update_texture(vram, 0, {}, memory.data(), 128);

    B b;
    const auto texel = b.floor(b.texcoord());
    const auto u = B::red(texel), v = B::green(texel);
    const auto word = b.round(b.mul(B::red(b.fetch(0, pair(b, b.add(b.floor(b.mul(u, b.value(0.25f))), B::red(b.constant(0))), b.add(v, B::green(b.constant(0)))))), b.value(65535)));
    const auto index = b.band(b.shr(word, b.mul(b.band(u, b.value(3)), b.value(4))), b.value(15));
    const auto color = b.round(b.mul(B::red(b.fetch(0, pair(b, b.add(index, B::blue(b.constant(0))), B::alpha(b.constant(0))))), b.value(65535)));
    b.discard(b.equal(color, b.value(0)));
    const auto channels = b.band(b.shr(color, b.value(0, 5, 10, 15)), b.value(31, 31, 31, 1));
    b.output(b.div(channels, b.value(31, 31, 31, 1)));
    DrawDesc d;
    d.program = c.program(b, "4-bit indices");
    d.textures[0] = vram;
    const std::vector<Float4> constants(1, Float4{float(page_x), float(page_y), float(palette_x), float(palette_y)});
    d.constants = constants;
    std::vector<Vertex> rectangle = c.rectangle(0, 0, 16, 16);
    for (Vertex& each : rectangle) each.s *= 16, each.t *= 16;
    c.draw(d, rectangle);

    const std::vector<uint8_t> drawn = c.bytes(c.color, Format::rgba8);
    int transparent = 0;
    for (uint32_t y = 0; y < 16; ++y) {
        for (uint32_t x = 0; x < 16; ++x) {
            const uint32_t in_page = memory[(page_y + y) * 64 + page_x + x / 4] >> (x % 4 * 4) & 15u;
            const uint32_t rgb = memory[palette_y * 64 + palette_x + in_page];
            const uint8_t* got = drawn.data() + (y * 16 + x) * 4;
            Rgba expected{0, 0, 255, 0};
            if (rgb) expected = {int(std::lround((rgb & 31) * 255 / 31.0)), int(std::lround((rgb >> 5 & 31) * 255 / 31.0)), int(std::lround((rgb >> 10 & 31) * 255 / 31.0)), int(rgb >> 15) * 255};
            else ++transparent;
            CHECK((Rgba{got[0], got[1], got[2], got[3]}) == expected);
        }
    }
    CHECK(transparent > 0);
}

TEST_CASE(what_is_missing_is_zero) {
    // Not a call for a graphics card, so without the null device: constants and textures that a program reads and nobody gives.
    const std::unique_ptr<Device> device = create_software_device();
    const Texture target = device->create_texture({1, 1, 1, Format::rgba8, true});
    B b;
    b.output(b.add(b.add(b.constant(3), b.sample(2, b.texcoord())), b.value(0.2f)));
    DrawDesc d;
    d.program = device->create_program(b.finish("nothing given"));
    const std::vector<Vertex> v = {at_pixel(0, 0, 1, 1), at_pixel(2, 0, 1, 1), at_pixel(0, 2, 1, 1)};
    d.vertices = v;
    PassDesc pass;
    pass.color = target;
    device->begin_pass(pass);
    device->draw(d);
    device->end_pass();
    uint8_t pixel[4] = {};
    CHECK(device->read_back(target, {}, pixel, 4));
    CHECK(pixel[0] == 51 && pixel[3] == 51);
}

TEST_MAIN_BEGIN
RUN(operations);
RUN(products_of_lanes);
RUN(lanes_signs_and_sizes);
RUN(whole_numbers);
RUN(elementary_functions);
RUN(reads_the_target);
RUN(program_writes_depth);
RUN(indices_and_palette);
RUN(what_is_missing_is_zero);
TEST_MAIN_END
