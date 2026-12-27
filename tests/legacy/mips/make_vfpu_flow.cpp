// The guest of test_vfpu_flow: what a prefix does when the code between it and its user is not straight, and the instructions of the PSP's vector unit that do not calculate: loads and stores, moves, control registers,
// branches, random numbers. Every function takes a block of memory in a0 and leaves its results in it, from kOut on.
#include "mips/asm/vfpu.hpp"

#include <functional>
#include <string>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;
using namespace nue::legacy::mips::test::vfpu;

static constexpr int32_t kOut = 256;
static constexpr uint32_t kMinus = source(minus(X), minus(Y), minus(Z), minus(W)), kAbsolute = source(absolute(X), absolute(Y), absolute(Z), absolute(W));
static const unsigned x = S(1, 0, 0), first = S(0, 0, 0), second = S(0, 1, 0), third_one = S(0, 2, 0);

static void begin(Assembler& a, const char* name) {                                       // S100 is the number at the start of the block, S000 to S030 are 0
    a.function(name);
    for (unsigned k = 0; k < 4; ++k) vzero(a, 1, S(0, k, 0));
    lv_s(a, x, 0, a0);
}
static void end(Assembler& a, Reg back = ra) {
    sv_s(a, first, kOut, a0);
    sv_s(a, second, kOut + 4, a0);
    a.jr(back);
    sv_s(a, third_one, kOut + 8, a0);
}

static void prefixes(Assembler& a) {
    begin(a, "straight");                                                                 // -x, x, 2: instructions of other kinds between, and of two prefixes the last one counts
    vpfxs(a, kMinus);
    a.addiu(t0, a0, 4);
    vnop(a);
    vmov(a, 1, first, x);
    vmov(a, 1, second, x);
    vpfxs(a, kMinus);
    vpfxs(a, source(two, X, X, X));
    vmov(a, 1, third_one, x);
    end(a);

    {                                                                                     // a1: jumps between the prefix and its user, past another prefix
        auto l = a.label();
        begin(a, "at_label");
        vpfxs(a, kMinus);
        a.bne(a1, zero, l);
        a.nop();
        vpfxs(a, kAbsolute);
        a.bind(l);
        vmov(a, 1, first, x);
        vmov(a, 1, second, x);
        end(a);
    }
    {                                                                                     // 0 - x + x + x: only the first round has the prefix
        begin(a, "loop");
        a.addiu(t0, zero, 3);
        vpfxt(a, kMinus);
        auto l = a.bound();
        vadd(a, 1, first, first, x);
        a.addiu(t0, t0, -1);
        a.bne(t0, zero, l);
        a.nop();
        end(a);
    }
    {                                                                                     // the prefix is set in the slot of the branch back: every round but the first has it
        begin(a, "loop_slot");
        a.addiu(t0, zero, 3);
        auto l = a.bound();
        vadd(a, 1, first, first, x);
        a.addiu(t0, t0, -1);
        a.bne(t0, zero, l);
        vpfxt(a, kMinus);
        vmov(a, 1, second, x);                                                            // vmov looks at s only, and uses up t as well
        vadd(a, 1, third_one, second, x);
        end(a);
    }
    auto uses = a.label(), leaves = a.label();
    {                                                                                     // -x, x: the function that is called takes the prefix of its caller
        begin(a, "over_call");
        a.move(t9, ra);
        vpfxs(a, kMinus);
        a.jal(uses);
        a.nop();
        vmov(a, 1, second, x);
        end(a, t9);
        a.function("uses_first");
        a.bind(uses);
        a.jr(ra);
        vmov(a, 1, first, x);
    }
    {                                                                                     // -x: and the other way round
        begin(a, "from_call");
        a.move(t9, ra);
        a.jal(leaves);
        a.nop();
        vmov(a, 1, first, x);
        end(a, t9);
        a.function("leaves_prefix");
        a.bind(leaves);
        a.jr(ra);
        vpfxs(a, kMinus);
    }
    {                                                                                     // -x in the slot of a jump, x behind it
        auto l = a.label();
        begin(a, "in_slot");
        vpfxs(a, kMinus);
        a.b(l);
        vmov(a, 1, first, x);
        vmov(a, 1, third_one, x);
        a.bind(l);
        vmov(a, 1, second, x);
        end(a);
    }
    {                                                                                     // -x: a branch that is not taken changes nothing. Then |x| from the slot of one that is
        auto l = a.label(), m = a.label();
        begin(a, "past_branch");
        vpfxs(a, kMinus);
        a.bne(zero, zero, l);
        a.nop();
        vmov(a, 1, first, x);
        a.b(m);
        vpfxs(a, kAbsolute);
        a.bind(l);
        vmov(a, 1, third_one, x);
        a.bind(m);
        vmov(a, 1, second, x);
        end(a);
    }
    {                                                                                     // a1 = 0: taken, the slot's |x|; otherwise the slot does not run: -x
        auto l = a.label(), m = a.label();
        begin(a, "likely");
        vpfxs(a, kMinus);
        a.beql(a1, zero, l);
        vpfxs(a, kAbsolute);
        vmov(a, 1, first, x);
        a.b(m);
        a.nop();
        a.bind(l);
        vmov(a, 1, second, x);
        a.bind(m);
        end(a);
    }
    begin(a, "forgotten");                                                                // x, x, x: vsync and vflush use up what is waiting, folded or not
    vpfxs(a, kMinus);
    vsync(a);
    vmov(a, 1, first, x);
    vpfxs(a, kMinus);
    vsync2(a);
    vflush(a);
    vmov(a, 1, second, x);
    a.syscall(1);
    vflush(a);
    vmov(a, 1, third_one, x);
    end(a);

    a.function("loads_ignore");                                                           // the quad of the block whole in C000, then into C010 with the prefix that was waiting: y clamped, z not written, the rest
    vone(a, 4, C(0, 1));
    vpfxd(a, destination(whole, unit, masked, whole));
    lv_q(a, C(0, 0), 0, a0);
    sv_q(a, C(0, 0), kOut, a0);
    a.addiu(t0, zero, 0);
    vmov(a, 4, C(0, 1), C(0, 0));
    a.jr(ra);
    sv_q(a, C(0, 1), kOut + 16, a0);

    begin(a, "seen");                                                                     // what mfvc and vmfvc read of a waiting prefix, and after it
    vpfxs(a, kMinus | 0x1B);
    vpfxt(a, 0x12345);
    vpfxd(a, 0x634);                                                                      // the first lane is written as it is
    for (unsigned k = 0; k < 3; ++k) {
        mfvc(a, t0, k);
        a.sw(t0, kOut + 16 + int32_t(4 * k), a0);
    }
    vmfvc(a, S(2, 0, 0), 0);
    sv_s(a, S(2, 0, 0), kOut + 28, a0);
    vmov(a, 1, first, x);
    mfvc(a, t0, 0);
    a.sw(t0, kOut + 32, a0);
    end(a);

    begin(a, "written");                                                                  // from registers: -x from a general one, |x| from one of the unit. The prefix set before is gone
    a.li(t0, kMinus);
    vpfxs(a, kAbsolute);
    mtvc(a, t0, 0);
    vmov(a, 1, first, x);
    a.li(t0, kAbsolute);
    mtv(a, t0, S(2, 0, 0));
    vpfxs(a, kMinus);
    vmtvc(a, 0, S(2, 0, 0));
    vmov(a, 1, second, x);
    end(a);

    begin(a, "system_call");                                                              // the host sees the prefix, and may change it
    vpfxs(a, kMinus);
    a.syscall(2);
    vmov(a, 1, first, x);
    end(a);

    begin(a, "two_kinds");                                                                // s waits at a label, t is known behind it, d comes from before: clamped(|x| - x) to -1 .. 1
    vpfxs(a, kAbsolute);
    vpfxd(a, destination(both_signs, whole, whole, whole));
    auto l = a.bound();
    vpfxt(a, kMinus);
    vadd(a, 1, first, x, x);
    vadd(a, 1, second, x, x);
    a.addiu(a1, a1, -1);
    a.bgtz(a1, l);
    a.nop();
    end(a);
}

static void memory(Assembler& a) {
    a.function("singles");                                                                // all 128, from the block to 512 bytes further on, with offsets of both signs
    a.addiu(t0, a0, 256);
    for (unsigned k = 0; k < 128; ++k) lv_s(a, k, int32_t(4 * k) - 256, t0);
    for (unsigned k = 0; k < 128; ++k) sv_s(a, k, int32_t(4 * k) + 256, t0);
    a.jr(ra);
    a.nop();
    a.function("moves");                                                                  // the same with general registers
    for (unsigned k = 0; k < 128; ++k) {
        a.lw(t0, int32_t(4 * k), a0);
        mtv(a, t0, k);
    }
    for (unsigned k = 0; k < 128; ++k) {
        mfv(a, t0, k);
        a.sw(t0, int32_t(4 * k) + 512, a0);
    }
    a.jr(ra);
    a.nop();
    for (unsigned k = 0; k < 64; ++k) {                                                   // a quad each: every column and row that lv.q can name, in and out again
        a.function("quad_" + std::to_string(k));
        lv_q(a, k, 16, a0);
        if (k & 1) sv_q_wb(a, k, 32, a0);
        else sv_q(a, k, 32, a0);
        a.jr(ra);
        a.nop();
    }
    const struct { const char* name; void (*append)(Assembler&, unsigned, int32_t, Reg); bool store; } halves[] = {{"lvl", lvl_q, false}, {"lvr", lvr_q, false}, {"svl", svl_q, true}, {"svr", svr_q, true}};
    for (const auto& h : halves) for (const bool row : {false, true}) {                  // a1: the address. C120 or R102 begins as the first quad of the block, and is stored at kOut
        const unsigned reg = row ? R(1, 0, 2) : C(1, 2);
        a.function(std::string(h.name) + (row ? "_row" : "_column"));
        lv_q(a, reg, 0, a0);
        h.append(a, reg, 8, a1);
        a.jr(ra);
        if (h.store) a.nop();
        else sv_q(a, reg, kOut, a0);
    }
    a.function("unaligned");                                                              // a quad from the address a1, a multiple of 4, to the address a2
    lvl_q(a, C(3, 1), 12, a1);
    lvr_q(a, C(3, 1), 0, a1);
    svl_q(a, C(3, 1), 12, a2);
    a.jr(ra);
    svr_q(a, C(3, 1), 0, a2);

    a.function("control");                                                                // the word at a0 into all sixteen, from general registers and from the unit's, and what is there then
    a.lw(t0, 0, a0);
    for (unsigned k = 0; k < 16; ++k) {
        mtvc(a, t0, k);
        mfvc(a, t1, k);
        a.sw(t1, kOut + int32_t(4 * k), a0);
    }
    lv_s(a, S(2, 1, 1), 4, a0);
    for (unsigned k = 0; k < 16; ++k) {
        vmtvc(a, k, S(2, 1, 1));
        vmfvc(a, S(2, 2, 2), k);
        sv_s(a, S(2, 2, 2), kOut + 64 + int32_t(4 * k), a0);
    }
    vmfvc(a, S(2, 2, 2), 40);
    sv_s(a, S(2, 2, 2), kOut + 128, a0);
    a.jr(ra);
    a.nop();
}

static void branches(Assembler& a) {
    // int <name>(int conditions): bit k when the branch on condition k is taken, bit 8 + k when its slot ran
    const struct { const char* name; void (*append)(Assembler&, unsigned, Assembler::Label); } kinds[] = {{"bvf", bvf}, {"bvt", bvt}, {"bvfl", bvfl}, {"bvtl", bvtl}};
    for (const auto& kind : kinds) {
        a.function(kind.name);
        mtvc(a, a0, 3);
        a.move(v0, zero);
        for (unsigned k = 0; k < 8; ++k) {
            auto taken = a.label(), next = a.label();
            kind.append(a, k, taken);
            a.ori(v0, v0, 0x100u << k);
            a.b(next);
            a.nop();
            a.bind(taken);
            a.ori(v0, v0, 1u << k);
            a.bind(next);
        }
        a.jr(ra);
        a.nop();
    }
    // int order(const float* triples): 0 when all of the first triple are below the second, 1 when some are, 2 when none is
    auto all = a.label(), some = a.label();
    a.function("order");
    lv_q(a, C(1, 0), 0, a0);
    lv_q(a, C(2, 0), 16, a0);
    vcmp(a, 3, LT, C(1, 0), C(2, 0));
    bvt(a, 5, all);
    a.addiu(v0, zero, 0);
    bvtl(a, 4, some);
    a.addiu(v0, zero, 1);
    a.addiu(v0, zero, 2);
    a.bind(some);
    a.bind(all);
    a.jr(ra);
    a.nop();
}

static void overlaps(Assembler& a) {
    // Each of these loads matrix 0 and matrix 1 from the block, does one thing and stores matrix 0
    const auto with = [&](const char* name, const std::function<void()>& what) {
        a.function(name);
        for (unsigned k = 0; k < 4; ++k) lv_q(a, C(0, k), int32_t(16 * k), a0);
        for (unsigned k = 0; k < 4; ++k) lv_q(a, C(1, k), int32_t(64 + 16 * k), a0);
        what();
        for (unsigned k = 0; k < 4; ++k) sv_q(a, C(0, k), kOut + int32_t(16 * k), a0);
        a.jr(ra);
        a.nop();
    };
    with("over_row", [&] { vadd(a, 4, C(0, 1), R(0, 0, 2), C(0, 1)); });
    with("over_shifted", [&] { vmul(a, 3, C(0, 2, 1), C(0, 2, 0), R(0, 1, 3)); });
    with("over_scale", [&] { vscl(a, 4, R(0, 0, 1), R(0, 0, 1), S(0, 2, 1)); });
    with("over_quaternion", [&] { vqmul(a, 4, C(0, 0), C(0, 0), C(1, 0)); });
    with("over_product", [&] { vmmul(a, 4, M(0), E(0), M(1)); });
    with("over_square", [&] { vmmul(a, 3, M(0, 1, 1), M(0, 1, 1), M(0, 1, 1)); });
    with("over_transposed", [&] { vmmov(a, 4, E(0), M(0)); });
    with("over_transform", [&] { vtfm(a, 4, R(0, 0, 3), E(0), R(0, 0, 3)); });
    with("over_pairs", [&] { vmmov(a, 2, M(0, 2, 2), E(0, 0, 2)); });
    with("over_wrapped", [&] { vmmov(a, 4, M(0, 1, 2), M(1, 3, 0)); });
    with("over_unpacked", [&] { vuc2ifs(a, 1, R(0, 0, 0), S(0, 2, 0)); });
    for (unsigned lane = 0; lane < 4; ++lane) for (const unsigned places : {0x01u, 0x04u, 0x1Eu, 0x0Au}) {
        with(("rotation_" + std::to_string(lane) + "_" + std::to_string(places)).c_str(), [&] { vrot(a, 4, C(0, 3), S(0, 3, lane), places); });
    }
    // float4x4 multiply: M000 = M000 * M100, and v = M100 * v for the four columns of M000
    with("multiply", [&] { vmmul(a, 4, M(3), E(0), M(1)); vmmov(a, 4, M(0), M(3)); });
    with("transform", [&] { for (unsigned k = 0; k < 4; ++k) vtfm(a, 4, C(0, k), E(1), C(0, k)); });
}

static void random_numbers(Assembler& a) {
    a.function("random");                                                                 // without a seed: 4 whole numbers, 3 from 1 to 2, 2 from 2 to 4, one of each
    vrndi(a, 4, C(0, 0));
    vrndf1(a, 3, C(0, 1));
    vrndf2(a, 2, C(0, 2));
    vrndi(a, 1, S(0, 2, 2));
    vrndf1(a, 1, S(0, 2, 3));
    vrndf2(a, 1, S(0, 1, 3));
    for (unsigned k = 0; k < 3; ++k) sv_q(a, C(0, k), kOut + int32_t(16 * k), a0);
    a.jr(ra);
    a.nop();
    a.function("seeded");                                                                 // the word at a0 is the seed, then with its sign changed by a prefix
    for (unsigned k = 0; k < 2; ++k) {
        lv_s(a, S(1, 2, 1), 0, a0);
        if (k) vpfxs(a, kMinus);
        vrnds(a, S(1, 2, 1));
        vzero(a, 4, C(0, 0));
        if (k) vpfxd(a, 0x100);                                                           // the mask is for the last lane alone
        vrndi(a, 3, C(0, 0));
        sv_q(a, C(0, 0), kOut + int32_t(16 * k), a0);
    }
    a.jr(ra);
    a.nop();
}

// void rounding(float* block, int mode): sums, products, quotients and conversions of the unit while coprocessor 1 has `mode`, with what coprocessor 1 makes of the first sum and vf2in of 2.5
static void rounding(Assembler& a) {
    a.function("rounding");
    lv_q(a, C(1, 0), 0, a0);
    lv_q(a, C(2, 0), 16, a0);
    a.lwc1(1, 0, a0);
    a.lwc1(2, 16, a0);
    a.ctc1(a1, 31);
    a.cop1(16, 2, 1, 3, 0);
    vadd(a, 4, C(0, 0), C(1, 0), C(2, 0));
    vsub(a, 4, C(0, 1), C(1, 0), C(2, 0));
    vmul(a, 4, C(0, 2), C(1, 0), C(2, 0));
    vdiv(a, 4, C(0, 3), C(1, 0), C(2, 0));
    vi2f(a, 4, C(3, 0), C(1, 0), 0);
    vscl(a, 4, C(3, 1), C(1, 0), S(2, 0, 0));
    vocp(a, 4, C(3, 2), C(1, 0));
    vmscl(a, 2, M(4), M(1), S(2, 0, 0));
    a.ctc1(zero, 31);
    for (unsigned k = 0; k < 4; ++k) sv_q(a, C(0, k), kOut + int32_t(16 * k), a0);
    for (unsigned k = 0; k < 3; ++k) sv_q(a, C(3, k), kOut + 64 + int32_t(16 * k), a0);
    sv_q(a, C(4, 0), kOut + 112, a0);
    a.jr(ra);
    a.swc1(3, kOut + 128, a0);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    prefixes(a);
    memory(a);
    branches(a);
    overlaps(a);
    random_numbers(a);
    rounding(a);
    return write_guest(argv[1], "vfpu_flow", a.program(Profile::allegrex, "vfpu_flow"), "prefix = \"vflow_\"\ncheckpoints = true\nfiles = 2");
}
