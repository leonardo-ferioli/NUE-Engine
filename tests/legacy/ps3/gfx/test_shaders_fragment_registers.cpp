// The registers of fragment programs: whole and half ones over each other, masks, conditions, precisions and scales.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {
const Vec4 kFirst{1.5f, -2, 0.25f, 8}, kSecond{3, 5, -7, 0.5f};

Vec4 with(const std::function<void(FragmentProgram&)>& write, uint32_t control = 0x40) {
    FragmentRun r;
    r.key.control = control;
    r.tex(0, kFirst);
    r.tex(1, kSecond);
    FragmentProgram f;
    write(f);
    f.end();
    return r.run(f) ? r.color() : Vec4{kNaN, kNaN, kNaN, kNaN};
}
}  // namespace

TEST_CASE(halves_of_a_register) {
    // Written as two halves, read as one: h2 lies in r1.xy, h3 in r1.zw.
    const Vec4 whole = with([](FragmentProgram& f) {
        f.op(fp::MOV, H(2), f_in(fp::TEX0));
        f.op(fp::MOV, H(3), f_in(fp::TEX0 + 1));
        f.op(fp::MOV, R(0), R(1));
    });
    CHECK(bits(whole) == (Bits4{0xC0003E00, 0x48003400, 0x45004200, 0x3800C700}));
    // Written as one, read as halves.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, R(1, "x"), k(std::bit_cast<float>(0xC0003E00u)));
        f.op(fp::MOV, R(1, "w"), k(std::bit_cast<float>(0x3800C700u)));
        f.op(fp::MOV, R(0, "xy"), H(2));
        f.op(fp::MOV, R(0, "zw"), H(3));
    }), {1.5f, -2, -7, 0.5f});
    // A masked write to one half leaves the other and the rest of its own.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, H(2), f_in(fp::TEX0));
        f.op(fp::MOV, H(3), f_in(fp::TEX0 + 1));
        f.op(fp::MOV, R(5), R(1));                                             // so that r1 is used both ways
        f.op(fp::MOV, H(2, "y"), k(9));
        f.op(fp::MOV, R(0, "xyz"), H(2));
        f.op(fp::MOV, R(0, "w"), H(3).x());
    }), {1.5f, 9, 0.25f, 3});
    // h0 is the colour when the control register says so; r0 written before it is gone.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, R(0), f_in(fp::TEX0 + 1));
        f.op(fp::MOV, H(0), f_in(fp::TEX0));
    }, 0), {1.5f, -2, 0.25f, 8});
    // Halves alone never touch each other.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, H(4), f_in(fp::TEX0));
        f.op(fp::MOV, H(5), f_in(fp::TEX0 + 1));
        f.op(fp::ADD, R(0), H(4), H(5));
    }), {4.5f, 3, -6.75f, 8.5f});
}

TEST_CASE(what_a_half_holds) {
    const auto half = [](float x) { return with([&](FragmentProgram& f) { f.op(fp::MOV, H(2), k(x)); f.op(fp::MOV, R(0), H(2)); })[0]; };
    CHECK_EQ(half(1.0f + 1.0f / 1024), 1.0f + 1.0f / 1024);
    CHECK_EQ(half(1.0f + 1.9f / 1024), 1.0f + 1.0f / 1024);                    // the rest is cut off
    CHECK_EQ(half(-65504.0f), -65504.0f);
    CHECK_EQ(half(70000.0f), kInfinity);
    CHECK_EQ(half(-70000.0f), -kInfinity);
    CHECK(std::isnan(half(kNaN)));
    // The same through the precision of the operation, with a whole register behind it.
    CHECK_EQ(with([&](FragmentProgram& f) { f.op(fp::MOV, R(0), k(1.0f + 1.9f / 1024)).precision(fp::Half); })[0], 1.0f + 1.0f / 1024);
}

TEST_CASE(precisions_and_scales) {
    const auto moved = [](const std::function<void(FragmentProgram&)>& how) { return with([&](FragmentProgram& f) { f.op(fp::MOV, R(0), f_in(fp::TEX0)); how(f); }); };
    CHECK_VEC(moved([](FragmentProgram& f) { f.precision(fp::Fixed12); }), {1.5f, -2, 0.25f, 2});
    CHECK_VEC(moved([](FragmentProgram& f) { f.precision(fp::Fixed9); }), {1, -1, 0.25f, 1});
    CHECK_VEC(moved([](FragmentProgram& f) { f.sat(); }), {1, 0, 0.25f, 1});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::Times2); }), {3, -4, 0.5f, 16});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::Times4); }), {6, -8, 1, 32});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::Times8); }), {12, -16, 2, 64});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::By2); }), {0.75f, -1, 0.125f, 4});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::By4); }), {0.375f, -0.5f, 0.0625f, 2});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::By8); }), {0.1875f, -0.25f, 0.03125f, 1});
    CHECK_VEC(moved([](FragmentProgram& f) { f.scale(fp::By8).sat(); }), {0.1875f, 0, 0.03125f, 1});      // scaled first
}

TEST_CASE(sources) {
    const auto moved = [](const Operand& o) { return with([&](FragmentProgram& f) { f.op(fp::MOV, R(1), f_in(fp::TEX0)); f.op(fp::MOV, R(0), o); }); };
    CHECK_VEC(moved(R(1).sw("wzyx")), {8, 0.25f, -2, 1.5f});
    CHECK_VEC(moved(-R(1)), {-1.5f, 2, -0.25f, -8});
    CHECK_VEC(moved(abs(R(1))), {1.5f, 2, 0.25f, 8});
    CHECK_VEC(moved(-abs(R(1).y())), {-2, -2, -2, -2});
    CHECK_VEC(moved(R(1).as(fp::Fixed12)), {1.5f, -2, 0.25f, 2});
    CHECK_VEC(moved(R(1).as(fp::Fixed9)), {1, -1, 0.25f, 1});
    CHECK_VEC(moved((-R(1)).as(fp::Saturated)), {-1, 0, -0.25f, -1});
    // The other two sources, with their modifiers where those of the first are not.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, R(1), f_in(fp::TEX0));
        f.op(fp::MOV, R(2), f_in(fp::TEX0 + 1));
        f.op(fp::MAD, R(0), k(2, 3, 4, 5).sw("yxwz"), -abs(R(1)), R(2).sw("wwxy").as(fp::Fixed12));
    }), {3 * -1.5f + 0.5f, 2 * -2 + 0.5f, 5 * -0.25f + 2, 4 * -8 + 2});
}

TEST_CASE(conditions) {
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, RC(), f_in(fp::TEX0)).cc();                              // 1.5, -2, 0.25, 8
        f.op(fp::MOV, R(0), k(1));
        f.op(fp::MOV, R(0), k(2)).when(LT);
        f.op(fp::MOV, R(0, "w"), k(3)).when(GT, "x");
        f.op(fp::MOV, R(0, "x"), k(4)).when(GT, "y");
    }), {1, 2, 1, 3});
    // The second register; the test in an instruction that sets the first; masked setting.
    CHECK_VEC(with([](FragmentProgram& f) {
        f.op(fp::MOV, RC(), k(0));
        f.op(fp::MOV, RC(), k(0)).cc();
        f.op(fp::SLT, RC("yz"), f_in(fp::TEX0), k(1)).cc(1);                   // 0, 1, 1, 0
        f.op(fp::MOV, R(0), k(5)).cc(0);
        f.op(fp::MOV, R(0), k(7)).when(NE, "xyzw", 1).cc(1);                   // and now 0, 7, 7, 0
        f.op(fp::MOV, R(0, "x"), k(8)).when(GE, "z", 1);
        f.op(fp::MOV, R(0, "w"), k(9)).when(EQ, "x", 1);
    }), {8, 7, 7, 9});
}

TEST_CASE(four_colours_and_the_depth) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(1, 2, 3, 4));
    f.op(fp::MOV, R(2), k(5, 6, 7, 8));
    f.op(fp::MOV, R(3), k(9, 10, 11, 12));
    f.op(fp::MOV, R(4), k(13, 14, 15, 16));
    f.op(fp::MOV, R(1, "z"), k(0.625f)).end();
    {
        FragmentRun r;
        r.key.control = 0x4E;
        r.key.targets = 15;
        CHECK(r.run(f));
        CHECK_VEC(r.color(0), {1, 2, 3, 4});
        CHECK_VEC(r.color(1), {5, 6, 7, 8});
        CHECK_VEC(r.color(2), {9, 10, 11, 12});
        CHECK_VEC(r.color(3), {13, 14, 15, 16});
        CHECK_EQ(r.in.depth, 0.625f);
        CHECK(r.shader.writes_depth && r.shader.color_outputs == 15 && !r.shader.uses_discard);
    }
    {
        FragmentRun r;
        r.key.targets = 2;
        CHECK(r.run(f));
        CHECK(r.in.outputs.size() == 1 && r.shader.color_outputs == 2 && !r.shader.writes_depth);
        CHECK_VEC(r.color(1), {5, 6, 7, 8});
        CHECK_EQ(r.in.depth, -1.0f);
    }
    FragmentProgram h;
    h.op(fp::MOV, H(0), k(1));
    h.op(fp::MOV, H(4), k(2));
    h.op(fp::MOV, H(6), k(3));
    h.op(fp::MOV, H(8), k(4)).end();
    FragmentRun r;
    r.key.control = 0;
    r.key.targets = 15;
    CHECK(r.run(h));
    for (uint32_t i = 0; i < 4; ++i) CHECK_EQ(r.color(i)[2], float(i + 1));
}

TEST_MAIN_BEGIN
RUN(halves_of_a_register);
RUN(what_a_half_holds);
RUN(precisions_and_scales);
RUN(sources);
RUN(conditions);
RUN(four_colours_and_the_depth);
TEST_MAIN_END
