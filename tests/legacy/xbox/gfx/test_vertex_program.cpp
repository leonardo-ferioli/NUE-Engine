// Vertex programs as shaders: what the shader computes against the interpreter of third_party/nv2a_vsh_cpu, for every operation alone and for whole programs at random, with
// constants through A0, rows of the constants that the program writes, and the position as a register to read.
//
// The two agree to 1e-5 of the value (2e-4 for the powers of LIT, whose logarithm is multiplied with up to 128). What the console does and the interpreter does not is in
// test_vertex_exceptions.cpp.
#include "test_vertex_words.hpp"

using namespace xbox_test;
namespace gfx = nue::legacy::xbox::gfx;

namespace {

std::array<Vec4, 16> random_vertex(Random& random, float low, float high) { std::array<Vec4, 16> a; for (Vec4& v4 : a) v4 = random.vector(low, high); return a; }
void random_constants(Random& random, KelvinState& s, float low, float high) { for (auto& row : s.constants) row = random.vector(low, high); }

// Compares the four texture coordinates, which leave the shader as the program wrote them.
bool same_coordinates(const Ran& shader, const Interpreted& chip, float tolerance) {
    bool same = true;
    for (uint32_t n = 0; n < 4; ++n) {
        const Vec4 &a = shader.out.at(5 + n), b = chip.output(9 + n);
        if (agree(a, b, tolerance)) continue;
        same = false;
        std::printf("  texture coordinate %u\n", n);
        print("shader", a);
        print("interpreter", b);
    }
    return same;
}
const auto kAll = [](const Nv2aVshCPUFullExecutionState&) { return true; };

struct MacCase { const char* name; Mac op; };
constexpr MacCase kMac[] = {{"mov", Mac::Mov}, {"mul", Mac::Mul}, {"add", Mac::Add}, {"mad", Mac::Mad}, {"dp3", Mac::Dp3}, {"dph", Mac::Dph}, {"dp4", Mac::Dp4}, {"dst", Mac::Dst}, {"min", Mac::Min},
    {"max", Mac::Max}, {"slt", Mac::Slt}, {"sge", Mac::Sge}};
struct IluCase { const char* name; Ilu op; float low, high, tolerance; };
constexpr IluCase kIlu[] = {{"mov", Ilu::Mov, -8, 8, 1e-5f}, {"rcp", Ilu::Rcp, -8, 8, 1e-5f}, {"rcc", Ilu::Rcc, -8, 8, 1e-5f}, {"rsq", Ilu::Rsq, -8, 8, 1e-5f}, {"exp", Ilu::Exp, -30, 30, 2e-5f},
    {"log", Ilu::Log, 1, 5000, 1e-5f}, {"lit", Ilu::Lit, 0.01f, 9, 2e-4f}};

}  // namespace

// Each MAC operation with operands from the vertex, the constants and a temporary, with swizzles and signs, and with small whole numbers so that equal ones and zeros occur.
TEST_CASE(every_mac_operation) {
    for (const MacCase& m : kMac) {
        const bool three = m.op == Mac::Mad;
        const Program p = {
            Slot().mac(Mac::Mov, v(3)).to_r(5, "xyzw"),
            Slot().mac(m.op, v(1), c(7), r(5)).to_o(9, "xyzw"),
            Slot().mac(m.op, -v(1).s("wzyx"), c(100).s("yyxz"), three ? -r(5).s("z") : In()).to_o(10, "xyzw"),
            Slot().mac(m.op, r(5).s("zxwy"), -v(2), r(5)).to_o(11, "xz"),
            Slot().mac(m.op, -c(191), r(5).s("w"), three ? v(4) : In()).to_o(12, "yzw").last(),
        };
        Random random(31 + uint32_t(m.op));
        KelvinState s = state_with(p);
        random_constants(random, s, -8, 8);
        Shader shader(s, (std::string("vertex_mac_") + m.name).c_str());
        bool same = true;
        for (unsigned n = 0; n < 200 && same; ++n) {
            std::array<Vec4, 16> a = random_vertex(random, -8, 8);
            if (n & 1) for (Vec4& v4 : a) for (float& f : v4) f = std::floor(f / 4);
            Interpreted chip;
            interpret(s, a, chip, kAll);
            same = same_coordinates(shader.run(a), chip, 1e-5f);
        }
        CHECK(same);
        if (!same) std::printf("  operation %s\n", m.name);
    }
}

TEST_CASE(every_ilu_operation) {
    for (const IluCase& m : kIlu) {
        const Program p = {
            Slot().ilu(m.op, v(1)).to_o(9, "xyzw", true),
            Slot().ilu(m.op, v(2).s("wzyx")).ilu_to_r(7, "xyzw"),
            Slot().ilu(m.op, c(20)).to_o(11, "yw", true),
            Slot().mac(Mac::Mov, r(7)).to_o(10, "xyzw").last(),
        };
        Random random(57 + uint32_t(m.op));
        KelvinState s = state_with(p);
        random_constants(random, s, m.low, m.high);
        Shader shader(s, (std::string("vertex_ilu_") + m.name).c_str());
        bool same = true;
        for (unsigned n = 0; n < 300 && same; ++n) {
            const std::array<Vec4, 16> a = random_vertex(random, m.low, m.high);
            Interpreted chip;
            interpret(s, a, chip, kAll);
            same = same_coordinates(shader.run(a), chip, m.tolerance);
        }
        CHECK(same);
        if (!same) std::printf("  operation %s\n", m.name);
    }
}

// Both units in one slot: they read before either writes, the ILU's temporary is r1, and the third place to write to belongs to one of them.
TEST_CASE(two_operations_in_a_slot) {
    const Program p = {
        Slot().mac(Mac::Mov, v(1)).to_r(1, "xyzw"),
        Slot().mac(Mac::Mov, v(2)).to_r(2, "xyzw"),
        Slot().mac(Mac::Mul, r(1), v(3)).to_r(2, "xyzw").ilu(Ilu::Rcp, r(2).s("y")).ilu_to_r1("xw").to_o(9, "xyzw", true),        // r2 of the slot before, twice
        Slot().mac(Mac::Add, r(2), r(1)).to_r(1, "xyz").ilu(Ilu::Mov, r(1)).ilu_to_r1("yw").to_o(10, "xyzw"),                     // both write r1.y: the ILU's stays
        Slot().mac(Mac::Mov, r(1)).to_o(11, "xyzw"),
        Slot().mac(Mac::Mov, r(2)).to_o(12, "xyzw").last(),
    };
    Random random(77);
    KelvinState s = state_with(p);
    Shader shader(s, "vertex_paired");
    for (unsigned n = 0; n < 50; ++n) {
        const std::array<Vec4, 16> a = random_vertex(random, 0.5f, 8);
        Interpreted chip;
        interpret(s, a, chip, kAll);
        const Ran ran = shader.run(a);
        CHECK(same_coordinates(ran, chip, 1e-5f));
        const float y = a[1][1];
        CHECK(agree(ran.out.at(7)[1], y));                          // r1.y as it was: read by the ILU before the MAC wrote it
    }
}

// Constants through A0: c[A0 + n] with whole and broken, positive and negative values, and beyond both ends of the memory, where the console reads zeros.
TEST_CASE(relative_constants) {
    const Program p = {
        Slot().mac(Mac::Arl, v(1).s("x")),
        Slot().mac(Mac::Mov, c(40)).relative().to_o(9, "xyzw"),
        Slot().mac(Mac::Mad, c(0).s("wzyx"), v(2), c(0)).relative().to_o(10, "xyzw"),
        Slot().mac(Mac::Arl, v(1).s("y")).ilu(Ilu::Mov, v(1)).to_o(11, "xyzw", true),
        Slot().mac(Mac::Mov, c(100)).relative().to_o(12, "xyzw").last(),
    };
    Random random(5);
    KelvinState s = state_with(p);
    random_constants(random, s, 1, 8);
    Shader shader(s, "vertex_relative");
    for (unsigned n = 0; n < 200; ++n) {
        std::array<Vec4, 16> a = random_vertex(random, 1, 8);
        a[1][0] = random.between(0, 151.9f);
        a[1][1] = random.between(-100, 91.9f);
        if (n % 3 == 0) { a[1][0] = std::floor(a[1][0]); a[1][1] = std::floor(a[1][1]); }
        Interpreted chip;
        interpret(s, a, chip, kAll);
        CHECK(same_coordinates(shader.run(a), chip, 1e-5f));
    }
    const auto read = [&](float address) {
        std::array<Vec4, 16> a{};
        a[1] = {address, address, 0, 0};
        return shader.run(a).out;
    };
    CHECK(read(2.9995f).at(5) == s.constants[43]);                  // the address is rounded up from 0.999
    CHECK(read(2.9f).at(5) == s.constants[42]);
    CHECK(read(-40).at(5) == s.constants[0]);
    for (const float outside : {152.0f, -41.0f, 1e9f, -1e9f, kInf, -kInf, kNaN}) CHECK(read(outside).at(5) == (Vec4{0, 0, 0, 0}));
    CHECK(read(1023).at(5) == (Vec4{0, 0, 0, 0}));
}

// A program may write to the constants and read them again, by number and through A0. The next vertex finds them as they were.
TEST_CASE(written_constants) {
    const Program p = {
        Slot().mac(Mac::Mov, v(1)).to_c(50, "xz"),
        Slot().ilu(Ilu::Rcp, v(2)).to_c(51, "y", true),
        Slot().mac(Mac::Arl, v(3)),
        Slot().mac(Mac::Mov, c(50)).to_o(9, "xyzw"),
        Slot().mac(Mac::Mov, c(0)).relative().to_o(10, "xyzw"),
        Slot().mac(Mac::Add, c(51), v(4)).to_o(11, "xyzw").last(),
    };
    Random random(8);
    KelvinState s = state_with(p);
    random_constants(random, s, 1, 8);
    Shader shader(s, "vertex_written_constants");
    for (unsigned n = 0; n < 60; ++n) {
        std::array<Vec4, 16> a = random_vertex(random, 1, 8);
        a[3][0] = 47.0f + float(n % 6);                             // the two rows and those around them
        Interpreted chip;
        interpret(s, a, chip, kAll);
        CHECK(same_coordinates(shader.run(a), chip, 1e-5f));
    }
}

// Programs of up to twenty random slots. Zeros, infinities and what lies near them are kept out: there the interpreter is not the console. LOG and LIT have their own cases.
TEST_CASE(programs_at_random) {
    Random random(1234);
    const auto source = [&](uint32_t constant, uint32_t input) {
        const uint32_t kind = random.below(10);
        In i = kind < 5 ? r(random.below(13)) : kind < 8 ? c(constant) : v(input);
        i.swizzle = random.below(3) ? random.below(256) : 0x1B;
        i.negated = random.below(4) == 0;
        return i;
    };
    const char* const masks[] = {"xyzw", "xyz", "x", "y", "z", "w", "xw", "yz"};
    const auto mask = [&] { return masks[random.below(8)]; };
    constexpr Mac kTemporaryMac[] = {Mac::Mov, Mac::Mul, Mac::Add, Mac::Mad, Mac::Dp3, Mac::Dph, Mac::Dp4, Mac::Min, Mac::Max};
    constexpr Ilu kTemporaryIlu[] = {Ilu::Mov, Ilu::Rcp, Ilu::Rcc, Ilu::Rsq};
    unsigned compared = 0, wrong = 0;
    for (unsigned round = 0; round < 300 && wrong < 3; ++round) {
        Program p;
        for (uint32_t n = 0; n < 12; ++n) p.push_back(Slot().mac(Mac::Mov, n & 1 ? c(n) : v(n)).to_r(n, "xyzw"));
        p.push_back(Slot().mac(Mac::Mov, v(13)).to_o(0, "xyzw"));
        for (uint32_t n = 1 + random.below(20); n--;) {
            Slot slot;
            const uint32_t constant = random.below(192), input = random.below(16);
            const In shared = source(constant, input);              // ILU and the C of the MAC are the same operand
            const bool mac = random.below(4) != 0, ilu = !mac || random.below(3) == 0;
            const uint32_t to = random.below(12);
            // Comparisons and the fraction of EXP make zeros: they go to outputs only.
            if (mac) {
                const uint32_t k = random.below(12);
                if (k < 9) { const Mac op = kTemporaryMac[k]; slot.mac(op, source(constant, input), op == Mac::Add ? shared : source(constant, input), shared).to_r(to, mask()); }
                else slot.mac(k == 9 ? Mac::Slt : k == 10 ? Mac::Sge : Mac::Dst, source(constant, input), source(constant, input)).to_o(9 + random.below(4), mask());
            }
            if (ilu) {
                const bool more = random.below(5) == 0 && !mac;
                slot.ilu(more ? Ilu::Exp : kTemporaryIlu[random.below(4)], shared);
                if (more) slot.to_o(9 + random.below(4), mask(), true);
                else if (mac) slot.ilu_to_r1(mask());
                else slot.ilu_to_r(to, mask());
            }
            if (!(slot.w[3] >> 12 & 15)) {
                const uint32_t where = random.below(6);
                const bool of_ilu = ilu && (!mac || random.coin());
                if (where < 3) slot.to_o(where == 0 ? 0 : 9 + random.below(4), mask(), of_ilu);
                else if (where == 3) slot.to_c(random.below(192), mask(), of_ilu);
            }
            p.push_back(slot);
        }
        const uint32_t seen = random.below(9);
        for (uint32_t n = 0; n < 4; ++n) p.push_back(Slot().mac(Mac::Mov, r(seen + n)).to_o(9 + n, random.coin() ? "xyzw" : "yw"));
        p.back().last();

        KelvinState s = state_with(p);
        random_constants(random, s, 0.3f, 2.5f);
        Shader shader(s, round < 40 ? ("vertex_random_" + std::to_string(round)).c_str() : nullptr);
        for (unsigned n = 0; n < 6; ++n) {
            const std::array<Vec4, 16> a = random_vertex(random, 0.3f, 2.5f);
            Interpreted chip;
            unsigned slot = 0;
            const bool tame = interpret(s, a, chip, [&](const Nv2aVshCPUFullExecutionState& at) {
                if (++slot <= 13) return true;
                const auto fine = [](float f) { const float size = std::fabs(f); return size > 1e-9f && size < 1e9f; };
                for (const float f : at.temp_regs) if (!fine(f)) return false;
                for (uint32_t k = 0; k < 4; ++k) if (!fine(at.output_regs[k])) return false;
                for (const float f : at.context_regs) if (!fine(f)) return false;
                for (const float f : at.output_regs) if (!(std::fabs(f) < 1e9f)) return false;
                return true;
            });
            if (!tame) continue;
            ++compared;
            // Differences of nearly equal numbers lose digits, and a program may do that again and again.
            if (!same_coordinates(shader.run(a), chip, 2e-3f)) { ++wrong; std::printf("  program %u\n", round); break; }
        }
    }
    std::printf("  %u vertices compared\n", compared);
    CHECK(compared > 400);
    CHECK_EQ(wrong, 0u);
}

// What the key is made of: the program's words from its first slot to its last one and nothing of the numbers.
TEST_CASE(keys) {
    const Program p = {Slot().mac(Mac::Mov, v(0)).to_o(0, "xyzw"), Slot().mac(Mac::Mul, v(3), c(9)).to_o(3, "xyzw").last()};
    KelvinState s = state_with(p);
    const gfx::Key key = gfx::vertex_key(s, 0xFFFF);
    KelvinState other = s;
    Random random(3);
    random_constants(random, other, -1, 1);
    other.attribute[4] = {1, 2, 3, 4};
    set(other, gfx::kLightMask, 0xFFFF);                            // of the fixed function
    set(other, gfx::kSkinMode, 3);
    other.program[2] = p[0].w;
    CHECK(gfx::vertex_key(other, 0xFFFF) == key);
    CHECK(gfx::vertex_key(s, 1 | 1 << 3) == key);                   // the program reads no more than these two
    CHECK(gfx::vertex_key(s, 1) != key);
    CHECK(gfx::vertex_key(s, 1) == gfx::vertex_key(s, 1 | 1 << 9));

    KelvinState moved = s;                                          // the same program elsewhere in the memory
    for (uint32_t n = 0; n < 2; ++n) moved.program[60 + n] = s.program[n];
    set(moved, gfx::kProgramStart, 60);
    CHECK(gfx::vertex_key(moved, 0xFFFF) == key);
    set(moved, gfx::kProgramStart, 61);
    CHECK(gfx::vertex_key(moved, 0xFFFF) != key);
    KelvinState foggy = s;
    set(foggy, gfx::kFogEnable, 1);
    set(foggy, gfx::kFogMode, 0x2601);
    CHECK(gfx::vertex_key(foggy, 0xFFFF) != key);
}

// Two binding numbers and what the renderer has to know to feed the shader.
TEST_CASE(what_the_renderer_is_told) {
    const Program p = {Slot().mac(Mac::Mov, v(0)).to_o(0, "xyzw"), Slot().mac(Mac::Add, v(3), c(9)).to_o(3, "xyzw"), Slot().mac(Mac::Mov, v(5)).to_o(9, "xyzw").last()};
    KelvinState s = state_with(p);
    s.attribute[5] = {4, 3, 2, 1};
    Shader shader(s, "vertex_inputs", 1 | 1 << 3 | 1 << 9 | 1 << 14);                                // v5 does not come with the vertex; v9 and v14 are not read
    CHECK(shader.made.kind == nue::d3d11x::dxbc::ShaderKind::Vertex);
    CHECK(shader.made.bindings[0].kind == nue::d3d11x::BindingKind::ConstantBuffer);
    CHECK_EQ(shader.made.bindings[0].binding, 0u);
    CHECK_EQ(shader.made.bindings[0].slot, 0u);
    CHECK(shader.made.bindings[0].size >= 208 * 16);
    std::vector<uint32_t> locations;
    for (const auto& in : shader.made.inputs) { locations.push_back(in.location); CHECK_EQ(in.component_type, 3u); CHECK_EQ(in.mask, 15u); }
    std::sort(locations.begin(), locations.end());
    CHECK(locations == (std::vector<uint32_t>{0, 3}));
    std::array<Vec4, 16> a{};
    a[5] = {9, 9, 9, 9};
    CHECK(shader.run(a).out.at(5) == (Vec4{4, 3, 2, 1}));
}

TEST_MAIN_BEGIN
    RUN(every_mac_operation);
    RUN(every_ilu_operation);
    RUN(two_operations_in_a_slot);
    RUN(relative_constants);
    RUN(written_constants);
    RUN(programs_at_random);
    RUN(keys);
    RUN(what_the_renderer_is_told);
TEST_MAIN_END
