// The guest of test_ee_float: every instruction of the Emotion Engine's coprocessor 1, each in functions of its own (ee_float_operations.hpp says which), its flags and control registers as the console's own test
// programs ask for them, its branches, and functions as programs have them.
#include "mips/ee_float_operations.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static void each_operation(Assembler& a) {
    for (const FloatOperation& o : kFloatOperations) {
        a.function(o.name);
        o.append(a, 0, 1, 2);
        a.jr(ra);
        a.nop();
        if (o.form == FloatForm::acc || o.form == FloatForm::compare) continue;
        if (o.form != FloatForm::root) {
            a.function(std::string(o.name) + "_to_first");
            a.jr(ra);
            o.append(a, 1, 1, 2);
        }
        if (o.form != FloatForm::one) {
            a.function(std::string(o.name) + "_to_second");
            o.append(a, 2, 1, 2);
            a.jr(ra);
            a.nop();
        }
    }
}

// int <name>(void): fcr31 = 0, constants in f1 and f2, one instruction with the result in f0, then what cfc1 reads: tests/cpu/ee_fpu/fcr.cpp
static void situations(Assembler& a) {
    const auto situation = [&](const char* name, uint32_t fs, uint32_t ft, void (*append)(Assembler& a, unsigned fd, unsigned fs, unsigned ft)) {
        a.function(name);
        a.ctc1(zero, 31);
        a.li(t0, fs);
        a.mtc1(t0, 1);
        a.li(t0, ft);
        a.mtc1(t0, 2);
        a.nop();
        append(a, 0, 1, 2);
        a.jr(ra);
        a.cfc1(v0, 31);
    };
    situation("root_of_minus_one", 0, 0xBF800000, [](Assembler& b, unsigned fd, unsigned, unsigned ft) { cop1::sqrt_s(b, fd, ft); });
    situation("zero_by_zero", 0, 0, cop1::div_s);
    situation("one_by_zero", 0x3F800000, 0, cop1::div_s);
    situation("not_a_number", 0x7F800001, 0x7F800001, cop1::add_s);
    situation("overflow", 0x7F7FFFFF, 0x7F7FFFFF, cop1::mul_s);
    situation("underflow_by_div", 0x00800000, 0x40400000, cop1::div_s);
    situation("inexact", 0x3F800000, 0x4040FFFF, cop1::div_s);

    // int control(int value): ctc1 $31, and back
    a.function("control");
    a.ctc1(a0, 31);
    a.nop();
    a.jr(ra);
    a.cfc1(v0, 31);
    // ctc1 to the register that says which processor this is, and to one that nobody has
    a.function("write_revision");
    a.ctc1(a0, 0);
    a.ctc1(a0, 16);
    a.jr(ra);
    a.cfc1(v0, 0);
    // void all_controls(int* out): the 32 numbers
    a.function("all_controls");
    for (unsigned n = 0; n < 32; ++n) {
        a.cfc1(t0, n);
        a.sw(t0, int32_t(4 * n), a0);
    }
    a.jr(ra);
    a.cfc1(zero, 31);
}

static void moves(Assembler& a) {
    for (const int offset : {0, 4, -4}) {
        const std::string name = offset < 0 ? "_minus_4" : "_" + std::to_string(offset);
        a.function("lwc1" + name);
        a.jr(ra);
        a.lwc1(0, offset, a0);
        a.function("swc1" + name);
        a.swc1(1, offset, a0);
        a.jr(ra);
        a.nop();
    }
    a.function("mfc1");
    a.jr(ra);
    a.mfc1(v0, 1);
    a.function("mfc1_to_zero");
    a.mfc1(zero, 1);
    a.jr(ra);
    a.nop();
    a.function("mtc1");
    a.jr(ra);
    a.mtc1(a0, 0);
    a.function("mtc1_zero");
    a.jr(ra);
    a.mtc1(zero, 0);
}

// int <name>(int before): the condition is set to `before`, c.lt.s $f1, $f2 follows, and the branch. 1 when it is taken, 100 more when its slot ran
static void branches(Assembler& a) {
    const struct { const char* name; void (*append)(Assembler& a, Assembler::Label l); } kinds[] = {
        {"bc1f", [](Assembler& b, Assembler::Label l) { b.bc1f(l); }}, {"bc1t", [](Assembler& b, Assembler::Label l) { b.bc1t(l); }}, {"bc1fl", cop1::bc1fl}, {"bc1tl", cop1::bc1tl}};
    for (const auto& kind : kinds) {
        auto taken = a.label();
        a.function(kind.name);
        a.sll(t0, a0, 23);
        a.ctc1(t0, 31);
        a.move(v0, zero);
        cop1::c_lt_s(a, 1, 2);
        a.nop();
        kind.append(a, taken);
        a.addiu(v0, v0, 100);
        a.jr(ra);
        a.nop();
        a.bind(taken);
        a.jr(ra);
        a.addiu(v0, v0, 1);
    }
}

static void functions(Assembler& a) {
    // float dot(const float* x, const float* y, int n): all but the last product go to the accumulator. n > 1
    {
        auto more = a.label();
        a.function("dot");
        a.mtc1(zero, 4);
        cop1::suba_s(a, 4, 4);
        a.bind(more);
        a.lwc1(1, 0, a0);
        a.lwc1(2, 0, a1);
        a.addiu(a2, a2, -1);
        a.addiu(a0, a0, 4);
        cop1::madda_s(a, 1, 2);
        a.bgtz(a2, more);
        a.addiu(a1, a1, 4);
        a.jr(ra);
        cop1::madd_s(a, 0, 4, 4);
    }
    // float unit(float* v): divides three numbers by their length, which it returns
    {
        a.function("unit");
        a.lwc1(1, 0, a0);
        a.lwc1(2, 4, a0);
        a.lwc1(3, 8, a0);
        cop1::mula_s(a, 1, 1);
        cop1::madda_s(a, 2, 2);
        cop1::madd_s(a, 0, 3, 3);
        cop1::sqrt_s(a, 0, 0);
        cop1::div_s(a, 1, 1, 0);
        cop1::div_s(a, 2, 2, 0);
        cop1::div_s(a, 3, 3, 0);
        a.swc1(1, 0, a0);
        a.swc1(2, 4, a0);
        a.jr(ra);
        a.swc1(3, 8, a0);
    }
    // int clamped(float value ($f1), float low ($f2), float high ($f3)): as a whole number
    a.function("clamped");
    cop1::max_s(a, 1, 1, 2);
    cop1::min_s(a, 1, 1, 3);
    cop1::cvt_w_s(a, 1, 1);
    a.jr(ra);
    a.mfc1(v0, 1);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    each_operation(a);
    situations(a);
    moves(a);
    branches(a);
    functions(a);
    return write_guest(argv[1], "ee_float", a.program(Profile::r5900, "ee_float"), "prefix = \"eef_\"\nchecked_returns = true\ncheckpoints = true\nfiles = 2");
}
