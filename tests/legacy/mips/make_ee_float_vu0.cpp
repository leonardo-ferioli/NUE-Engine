// The guest of test_ee_float_vu0: vector unit 0 in macro mode. Every vector operation in functions of its own (ee_float_vu0_operations.hpp says which), the divider, conversions, random numbers, clipping, integer
// registers, control registers, the unit's memory, its programs; functions whose flags are read in one place and not in another; and a transformation as programs have it.
#include "mips/ee_float_vu0_operations.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static void finish(Assembler& a) {
    a.jr(ra);
    a.nop();
}

static void vectors(Assembler& a) {
    for (const VectorOperation& o : vector_operations()) {
        const bool cross = o.symbol == 'o';                                    // xyz is the only field it has
        for (const DestName& d : kDests) {
            if (cross && d.dest != vu0::xyzw) continue;
            a.function(o.name + "_" + d.name);
            o.append(a, cross ? unsigned(vu0::xyz) : d.dest, 3, 1, 2);
            finish(a);
        }
        if (o.flags()) {
            a.function(o.name + "_unseen");
            o.append(a, vu0::xyz, 3, 1, 2);
            a.jr(ra);
            vu0::vsub(a, vu0::w, 4, 0, 0);
        }
        if (o.to_acc) continue;
        const unsigned dest = cross ? vu0::xyz : vu0::xyzw;
        a.function(o.name + "_to_first");
        a.jr(ra);
        o.append(a, dest, 1, 1, 2);
        a.function(o.name + "_to_second");
        o.append(a, dest, 2, 1, 2);
        finish(a);
        a.function(o.name + "_to_zero");
        o.append(a, dest, 0, 1, 2);
        finish(a);
    }
    for (const LaneOperation& o : kLaneOperations) {
        for (const DestName& d : kDests) {
            a.function(std::string(o.name) + "_" + d.name);
            o.append(a, d.dest, 3, 1);
            finish(a);
        }
        a.function(std::string(o.name) + "_to_itself");
        o.append(a, vu0::xyzw, 1, 1);
        finish(a);
        a.function(std::string(o.name) + "_to_zero");
        o.append(a, vu0::xyzw, 0, 1);
        finish(a);
    }
}

static void divider_and_others(Assembler& a) {
    const char* const lanes = "xyzw";
    for (unsigned s = 0; s < 4; ++s) {
        const unsigned t = (s + 1) % 4;                                        // vf1.x with vf2.y, y with z, z with w, w with x
        const std::string ending = std::string("_") + lanes[s];
        a.function("vdiv" + ending);
        vu0::vdiv(a, 1, vu0::Lane(s), 2, vu0::Lane(t));
        vu0::vwaitq(a);
        finish(a);
        a.function("vsqrt" + ending);
        vu0::vsqrt(a, 2, vu0::Lane(t));
        finish(a);
        a.function("vrsqrt" + ending);
        vu0::vrsqrt(a, 1, vu0::Lane(s), 2, vu0::Lane(t));
        finish(a);
        a.function("vmtir" + ending);
        vu0::vmtir(a, 5, 1, vu0::Lane(s));
        vu0::vmtir(a, 0, 1, vu0::Lane(s));
        finish(a);
        a.function("vrinit" + ending);                                          // R from a lane of vf1, then R in all of vf3
        vu0::vrinit(a, 1, vu0::Lane(s));
        vu0::vrget(a, vu0::xyzw, 3);
        finish(a);
        a.function("vrxor" + ending);
        vu0::vrxor(a, 1, vu0::Lane(s));
        vu0::vrget(a, vu0::xz, 3);
        finish(a);
    }
    a.function("vrnext");
    vu0::vrnext(a, vu0::xyzw, 3);
    finish(a);
    a.function("vrnext_to_zero");
    vu0::vrnext(a, vu0::xyzw, 0);
    finish(a);
    a.function("vmfir");
    vu0::vmfir(a, vu0::xyzw, 3, 5);
    vu0::vmfir(a, vu0::y, 4, 0);
    finish(a);
    a.function("vclipw");
    vu0::vclipw(a, 1, 2);
    vu0::vnop(a);
    a.jr(ra);
    vu0::cfc2(a, v0, vu0::kClip);
    // Four in a row, each of them read: what a program that clips a triangle does. int clip4(int out[4])
    a.function("clip4");
    for (unsigned n = 0; n < 4; ++n) {
        vu0::vclipw(a, 1 + n, 0);
        vu0::cfc2(a, t0, vu0::kClip);
        a.sw(t0, int32_t(4 * n), a0);
    }
    finish(a);
}

// vi1 = vi2 op vi3, the operands from a0 and a1 as in tests/cpu/vu0_macro/integer.cpp; v0 is what cfc2 reads
static void integers(Assembler& a) {
    const struct { const char* name; void (*append)(Assembler& a, unsigned id, unsigned is, unsigned it); } kinds[] = {{"viadd", vu0::viadd}, {"visub", vu0::visub}, {"viand", vu0::viand}, {"vior", vu0::vior}};
    const auto read = [&] { a.jr(ra); vu0::cfc2(a, v0, 1); };
    const auto operands = [&] {
        a.li(t0, 0x1337);
        vu0::ctc2(a, t0, 1);
        vu0::ctc2(a, a0, 2);
        vu0::ctc2(a, a1, 3);
    };
    for (const auto& kind : kinds) {
        a.function(kind.name);
        operands();
        kind.append(a, 1, 2, 3);
        read();
        a.function(std::string(kind.name) + "_to_first");
        operands();
        kind.append(a, 2, 2, 3);
        a.jr(ra);
        vu0::cfc2(a, v0, 2);
        a.function(std::string(kind.name) + "_to_zero");
        operands();
        kind.append(a, 0, 2, 3);
        vu0::vior(a, 1, 0, 0);
        read();
    }
    for (int n = -16; n < 16; ++n) {
        a.function(std::string("viaddi_") + (n < 0 ? "minus_" : "") + std::to_string(n < 0 ? -n : n));
        operands();
        vu0::viaddi(a, 1, 2, n);
        read();
    }
    a.function("viaddi_to_zero");
    operands();
    vu0::viaddi(a, 0, 2, 4);
    vu0::vior(a, 1, 0, 0);
    read();
}

static void moves(Assembler& a) {
    a.function("qmfc2");
    a.jr(ra);
    vu0::qmfc2(a, v0, 1);
    a.function("qmfc2_constant");
    vu0::qmfc2(a, v0, 0);
    vu0::qmfc2(a, zero, 1);
    finish(a);
    a.function("qmtc2");
    vu0::qmtc2(a, a0, 3);
    vu0::qmtc2(a, a0, 0);
    vu0::qmtc2(a, zero, 4);
    finish(a);
    a.function("interlocked");                                                  // the forms that wait, one of each
    vu0::qmfc2(a, v0, 1, vu0::wait);
    vu0::qmtc2(a, a0, 3, vu0::wait);
    vu0::cfc2(a, v1, 5, vu0::wait);
    vu0::ctc2(a, a0, 6, vu0::wait);
    vu0::cfc2(a, zero, 1, vu0::wait);
    finish(a);
    for (const int offset : {0, 16, -16}) {
        const std::string ending = offset < 0 ? "_minus_16" : "_" + std::to_string(offset);
        a.function("lqc2" + ending);
        vu0::lqc2(a, 3, offset, a0);
        finish(a);
        a.function("sqc2" + ending);
        a.jr(ra);
        vu0::sqc2(a, 1, offset, a0);
    }
    a.function("lqc2_to_zero");
    vu0::lqc2(a, 0, 0, a0);
    finish(a);
    a.function("sqc2_zero");
    vu0::sqc2(a, 0, 0, a0);
    finish(a);
    for (unsigned n = 0; n < 32; ++n) {
        a.function("cfc2_" + std::to_string(n));
        a.jr(ra);
        vu0::cfc2(a, v0, n);
        a.function("ctc2_" + std::to_string(n));                                // and what is there afterwards
        vu0::ctc2(a, a0, n);
        vu0::vnop(a);
        vu0::cfc2(a, v0, n);
        finish(a);
    }
    a.function("cfc2_to_zero");
    vu0::cfc2(a, zero, vu0::kI);
    finish(a);
}

static void unit(Assembler& a) {
    const struct { const char* name; void (*append)(Assembler& a, unsigned dest, unsigned vf, unsigned vi); } kinds[] = {{"vlqi", vu0::vlqi}, {"vlqd", vu0::vlqd}, {"vsqi", vu0::vsqi}, {"vsqd", vu0::vsqd}};
    for (const auto& kind : kinds) {
        for (const DestName& d : kDests) {
            a.function(std::string(kind.name) + "_" + d.name);
            kind.append(a, d.dest, 3, 5);
            finish(a);
        }
        a.function(std::string(kind.name) + "_of_zero");                        // with vf0 the constant is stored, and nothing loaded; with vi0 nothing counts
        kind.append(a, vu0::xyzw, 0, 5);
        kind.append(a, vu0::xyzw, 3, 0);
        finish(a);
    }
    const struct { const char* name; vu0::Dest dest; } lanes[] = {{"_x", vu0::x}, {"_y", vu0::y}, {"_z", vu0::z}, {"_w", vu0::w}};
    for (const auto& lane : lanes) {
        a.function(std::string("vilwr") + lane.name);
        vu0::vilwr(a, lane.dest, 6, 5);
        finish(a);
        a.function(std::string("viswr") + lane.name);
        vu0::viswr(a, lane.dest, 6, 5);
        finish(a);
    }
    a.function("vilwr_to_zero");
    vu0::vilwr(a, vu0::x, 0, 5);
    finish(a);
    a.function("vcallms");
    vu0::vcallms(a, 0x1238);
    finish(a);
    a.function("vcallmsr");
    vu0::ctc2(a, a0, vu0::kStart0);
    vu0::vcallmsr(a);
    finish(a);
    const struct { const char* name; void (*append)(Assembler& a, Assembler::Label l); } branches[] = {{"bc2f", vu0::bc2f}, {"bc2t", vu0::bc2t}, {"bc2fl", vu0::bc2fl}, {"bc2tl", vu0::bc2tl}};
    for (const auto& b : branches) {                                            // 1 when it is taken, 100 more when its slot ran
        auto taken = a.label();
        a.function(b.name);
        a.move(v0, zero);
        b.append(a, taken);
        a.addiu(v0, v0, 100);
        finish(a);
        a.bind(taken);
        a.jr(ra);
        a.addiu(v0, v0, 1);
    }
}

// Who reads the flags, and when. vf1 to vf4 are the caller's
static void flags(Assembler& a) {
    // int status_and_mac(int* mac): the second operation is the one that counts, but the bits that stay are of both
    a.function("flags_of_the_last");
    vu0::vadd(a, vu0::xyzw, 5, 1, 2);
    vu0::vmul(a, vu0::xyz, 6, 3, 4);
    vu0::cfc2(a, t0, vu0::kMac);
    a.sw(t0, 0, a0);
    a.jr(ra);
    vu0::cfc2(a, v0, vu0::kStatus);
    // the same two, with a reader after each
    a.function("flags_of_both");
    vu0::vadd(a, vu0::xyzw, 5, 1, 2);
    vu0::cfc2(a, t0, vu0::kMac);
    a.sw(t0, 0, a0);
    vu0::cfc2(a, t0, vu0::kStatus);
    a.sw(t0, 4, a0);
    vu0::vmul(a, vu0::xyz, 6, 3, 4);
    vu0::cfc2(a, t0, vu0::kMac);
    a.sw(t0, 8, a0);
    a.jr(ra);
    vu0::cfc2(a, v0, vu0::kStatus);
    // int flags_on_one_way(int which): the first operation is read only when `which` is not 0
    {
        auto read = a.label();
        a.function("flags_on_one_way");
        vu0::vadd(a, vu0::xyzw, 5, 1, 2);
        a.bne(a0, zero, read);
        a.move(v0, zero);
        vu0::vmul(a, vu0::xyz, 6, 3, 4);
        finish(a);
        a.bind(read);
        a.jr(ra);
        vu0::cfc2(a, v0, vu0::kMac);
    }
    // int flags_around_a_loop(int n): the reader stands at the top, the operation in the slot of the branch that goes back there. The sum of what MAC was, n times
    {
        auto top = a.label();
        a.function("flags_around_a_loop");
        a.move(v0, zero);
        vu0::vsub(a, vu0::xyzw, 5, 1, 1);
        a.bind(top);
        vu0::cfc2(a, t0, vu0::kMac);
        a.addiu(a0, a0, -1);
        a.addu(v0, v0, t0);
        vu0::vadd(a, vu0::xyzw, 5, 1, 2);
        a.bgtz(a0, top);
        vu0::vmul(a, vu0::xyz, 6, 3, 4);
        finish(a);
    }
    // int flags_for_a_callee(void): the function that is called reads what the slot of the call leaves
    {
        auto reader = a.label();
        a.function("flags_for_a_callee");
        a.addiu(sp, sp, -16);
        a.sd(ra, 0, sp);
        a.jal(reader);
        vu0::vadd(a, vu0::xyzw, 5, 1, 2);
        a.ld(ra, 0, sp);
        a.jr(ra);
        a.addiu(sp, sp, 16);
        a.function("flags_reader");
        a.bind(reader);
        a.jr(ra);
        vu0::cfc2(a, v0, vu0::kMac);
    }
    // int flags_cleared(void): the bits that stay are set to 0 between the two
    a.function("flags_cleared");
    vu0::vadd(a, vu0::xyzw, 5, 1, 2);
    vu0::ctc2(a, zero, vu0::kStatus);
    vu0::vmul(a, vu0::xyz, 6, 3, 4);
    a.jr(ra);
    vu0::cfc2(a, v0, vu0::kStatus);
}

static void functions(Assembler& a) {
    // void transform(quad* out, const quad* in, int n, const quad matrix[4]): out = matrix * in, divided by w
    {
        auto next = a.label();
        a.function("transform");
        for (unsigned n = 0; n < 4; ++n) vu0::lqc2(a, 4 + n, int32_t(16 * n), a3);
        a.bind(next);
        vu0::lqc2(a, 8, 0, a1);
        a.addiu(a1, a1, 16);
        a.addiu(a2, a2, -1);
        vu0::vmulax(a, vu0::xyzw, 4, 8);
        vu0::vmadday(a, vu0::xyzw, 5, 8);
        vu0::vmaddaz(a, vu0::xyzw, 6, 8);
        vu0::vmaddw(a, vu0::xyzw, 9, 7, 8);
        vu0::vdiv(a, 0, vu0::W, 9, vu0::W);
        vu0::vwaitq(a);
        vu0::vmulq(a, vu0::xyz, 9, 9);
        vu0::sqc2(a, 9, 0, a0);
        a.bgtz(a2, next);
        a.addiu(a0, a0, 16);
        finish(a);
    }
    // vf3.xyz = vf1 x vf2, through the accumulator
    a.function("cross");
    vu0::vopmula(a, 1, 2);
    a.jr(ra);
    vu0::vopmsub(a, 3, 2, 1);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    vectors(a);
    divider_and_others(a);
    integers(a);
    moves(a);
    unit(a);
    flags(a);
    functions(a);
    return write_guest(argv[1], "ee_float_vu0", a.program(Profile::r5900, "ee_float_vu0"),
                       "prefix = \"eev_\"\nruntime_header = \"mips/ee_float_memory.h\"\nchecked_returns = true\ncheckpoints = true\nfiles = 4");
}
