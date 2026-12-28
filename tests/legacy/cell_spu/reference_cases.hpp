// Every instruction that computes, as a pair: the function of ops.h and that of reference.hpp, from the table of instructions. And operands to try them with.
#pragma once
#include "decode/spu_isa.hpp"
#include "reference.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nue::legacy::cell_spu::test {

using reference::Quad;

struct Case {
    isa::Op op;
    // `c` is rc, or rt where the instruction reads it. Both go through a pointer, so the compiler computes nothing before the host is in the SPU's state.
    void (*run)(SPURegister& r, SPURegister& fpscr, const SPURegister& a, const SPURegister& b, const SPURegister& c, int32_t imm);
    void (*want)(Quad& r, Quad& fpscr, const Quad& a, const Quad& b, const Quad& c, int32_t imm);
    const char* name() const { return isa::info(op).name; }
    isa::Shape shape() const { return isa::info(op).shape; }
    isa::Format format() const { return isa::info(op).format; }
};

#define SPU_CASE(op, compute, expect) \
    all.push_back({isa::Op::op, \
        []([[maybe_unused]] SPURegister& r, [[maybe_unused]] SPURegister& f, [[maybe_unused]] const SPURegister& a, [[maybe_unused]] const SPURegister& b, [[maybe_unused]] const SPURegister& c, \
           [[maybe_unused]] int32_t i) { compute; }, \
        []([[maybe_unused]] Quad& r, [[maybe_unused]] Quad& f, [[maybe_unused]] const Quad& a, [[maybe_unused]] const Quad& b, [[maybe_unused]] const Quad& c, [[maybe_unused]] int32_t i) { expect; }});
#define SPU_CASE_TAB(op, fn) SPU_CASE(op, r = fn(a, b), r = reference::op(a, b))
#define SPU_CASE_TABT(op, fn) SPU_CASE(op, r = fn(a, b, c), r = reference::op(a, b, c))
#define SPU_CASE_TABC(op, fn) SPU_CASE_TABT(op, fn)
#define SPU_CASE_TA(op, fn) SPU_CASE(op, r = fn(a), r = reference::op(a))
#define SPU_CASE_TAI(op, fn) SPU_CASE(op, r = fn(a, i), r = reference::op(a, i))
#define SPU_CASE_TAO(op, fn) SPU_CASE_TAI(op, fn)
#define SPU_CASE_TAN(op, fn) SPU_CASE_TAI(op, fn)
#define SPU_CASE_TAM(op, fn) SPU_CASE_TAI(op, fn)
#define SPU_CASE_TAF(op, fn) SPU_CASE_TAI(op, fn)
#define SPU_CASE_TAS(op, fn) SPU_CASE_TAI(op, fn)
#define SPU_CASE_TI(op, fn) SPU_CASE(op, r = fn(i), r = reference::op(i))
#define SPU_CASE_TU(op, fn) SPU_CASE(op, r = fn(uint32_t(i)), r = reference::op(uint32_t(i)))
#define SPU_CASE_TTU(op, fn) SPU_CASE(op, r = fn(c, uint32_t(i)), r = reference::op(c, uint32_t(i)))
#define SPU_CASE_TABX(op, fn) SPU_CASE(op, r = fn(a, b, f), r = reference::op(a, b, f))
#define SPU_CASE_TABTX(op, fn) SPU_CASE(op, r = fn(a, b, c, f), r = reference::op(a, b, c, f))
#define SPU_CASE_TAX(op, fn) SPU_CASE(op, r = fn(a, f), r = reference::op(a, f))
#define SPU_CASE_FR(op, fn) SPU_CASE(op, r = fn(f), r = reference::op(f))
#define SPU_CASE_FW(op, fn) SPU_CASE(op, fn(f, a), reference::op(f, a))
// Not one that computes: the tests of the interpreter have them.
#define SPU_CASE_LD(op, fn)
#define SPU_CASE_LX(op, fn)
#define SPU_CASE_LA(op, fn)
#define SPU_CASE_LR(op, fn)
#define SPU_CASE_SD(op, fn)
#define SPU_CASE_SX(op, fn)
#define SPU_CASE_SA(op, fn)
#define SPU_CASE_SR(op, fn)
#define SPU_CASE_HAB(op, fn)
#define SPU_CASE_HAI(op, fn)
#define SPU_CASE_BR(op, fn)
#define SPU_CASE_BA(op, fn)
#define SPU_CASE_BRL(op, fn)
#define SPU_CASE_BAL(op, fn)
#define SPU_CASE_BRC(op, fn)
#define SPU_CASE_BI(op, fn)
#define SPU_CASE_BIL(op, fn)
#define SPU_CASE_IR(op, fn)
#define SPU_CASE_BIC(op, fn)
#define SPU_CASE_HI(op, fn)
#define SPU_CASE_HA(op, fn)
#define SPU_CASE_HR(op, fn)
#define SPU_CASE_ST(op, fn)
#define SPU_CASE_STD(op, fn)
#define SPU_CASE_NO(op, fn)
#define SPU_CASE_MF(op, fn)
#define SPU_CASE_MT(op, fn)
#define SPU_CASE_CR(op, fn)
#define SPU_CASE_CW(op, fn)

inline std::vector<Case> make_cases() {
    std::vector<Case> all;
#define SPU_OP(op, function, name, format, opcode, shape) SPU_CASE_##shape(op, function)
#include "decode/ops.inc"
    return all;
}
inline const std::vector<Case>& cases() { static const std::vector<Case> all = make_cases(); return all; }
// The ten that exist twice, by integers.
inline std::vector<Case> exact_cases() {
    std::vector<Case> all;
    SPU_CASE_TAB(fa, exact::spu_fa) SPU_CASE_TAB(fs, exact::spu_fs) SPU_CASE_TAB(fm, exact::spu_fm)
    SPU_CASE_TABC(fma, exact::spu_fma) SPU_CASE_TABC(fms, exact::spu_fms) SPU_CASE_TABC(fnms, exact::spu_fnms)
    SPU_CASE_TAF(csflt, exact::spu_csflt) SPU_CASE_TAF(cuflt, exact::spu_cuflt) SPU_CASE_TAS(cflts, exact::spu_cflts) SPU_CASE_TAS(cfltu, exact::spu_cfltu)
    return all;
}
inline const Case& case_of(isa::Op op) {
    for (const Case& c : cases()) if (c.op == op) return c;
    std::printf("no case for %s\n", isa::info(op).name);
    std::exit(2);
}

// Those that leave flags of single precision, in the form that does so. The others of cases() are to leave FPSCR alone.
#define SPU_CASE_TAFX(op, fn) SPU_CASE(op, r = fn(a, i, f), r = reference::op(a, i, f))
inline std::vector<Case> noting_cases() {
    std::vector<Case> all;
    SPU_CASE_TABX(fa, spu_fa) SPU_CASE_TABX(fs, spu_fs) SPU_CASE_TABX(fm, spu_fm) SPU_CASE_TABX(fi, spu_fi)
    SPU_CASE_TABTX(fma, spu_fma) SPU_CASE_TABTX(fms, spu_fms) SPU_CASE_TABTX(fnms, spu_fnms)
    SPU_CASE_TAX(frest, spu_frest) SPU_CASE_TAX(frsqest, spu_frsqest) SPU_CASE_TAFX(csflt, spu_csflt) SPU_CASE_TAFX(cuflt, spu_cuflt)
    return all;
}
inline std::vector<Case> exact_noting_cases() {                         // and by integers: no state of the host
    std::vector<Case> all;
    SPU_CASE_TABX(fa, exact::spu_fa) SPU_CASE_TABX(fs, exact::spu_fs) SPU_CASE_TABX(fm, exact::spu_fm) SPU_CASE_TABX(fi, spu_fi)
    SPU_CASE_TABTX(fma, exact::spu_fma) SPU_CASE_TABTX(fms, exact::spu_fms) SPU_CASE_TABTX(fnms, exact::spu_fnms)
    SPU_CASE_TAX(frest, spu_frest) SPU_CASE_TAX(frsqest, spu_frsqest) SPU_CASE_TAFX(csflt, exact::spu_csflt) SPU_CASE_TAFX(cuflt, exact::spu_cuflt)
    return all;
}
// Every instruction as the processor does it, and the interpreter with it.
inline std::vector<Case> whole_cases() {
    std::vector<Case> all = cases();
    for (const Case& x : noting_cases()) for (Case& c : all) if (c.op == x.op) c = x;
    return all;
}

// What its operands are: singles, doubles, or else whole numbers and bits.
inline bool is_single(const Case& c) { return (c.op >= isa::Op::fa && c.op <= isa::Op::fcmgt && c.op != isa::Op::csflt && c.op != isa::Op::cuflt) || c.op == isa::Op::fesd; }
inline bool is_double(const Case& c) { return c.op >= isa::Op::dfa && c.op <= isa::Op::frds && c.op != isa::Op::fesd; }
inline bool has_fpscr(const Case& c) { return (isa::info(c.op).uses & isa::kFpscr) || isa::notes(c.op); }
inline int operands(const Case& c) {                                    // registers that go in
    const uint16_t uses = isa::info(c.op).uses;
    return (uses & isa::kReadsA ? 1 : 0) + (uses & isa::kReadsB ? 1 : 0) + (uses & (isa::kReadsC | isa::kReadsT) ? 1 : 0);
}
// Every number an instruction can have; for 16 and 18 bits the edges and some between.
inline std::vector<int32_t> numbers(const Case& c) {
    std::vector<int32_t> all;
    const auto from_to = [&](int32_t from, int32_t to, int32_t step) { for (int32_t n = from; n <= to; n += step) all.push_back(n); };
    switch (c.format()) {
        case isa::Format::RI7: c.shape() == isa::Shape::TAN ? from_to(0, 127, 1) : from_to(-64, 63, 1); break;
        case isa::Format::RI8: from_to(0, 255, 1); break;
        case isa::Format::RI10: from_to(-512, 511, 1); break;
        case isa::Format::RI16: c.shape() == isa::Shape::TI ? (from_to(-32768, 32767, 251), from_to(-3, 3, 1), all.push_back(32767)) : (from_to(0, 65535, 251), from_to(65530, 65535, 1)); break;
        case isa::Format::RI18: from_to(0, 262143, 1021), from_to(262140, 262143, 1); break;
        default: all.push_back(0); break;
    }
    return all;
}

// ---- numbers at random, the same in every run
class Random {
public:
    explicit Random(uint64_t seed = 0x9E3779B97F4A7C15ull) : s_(seed) {}
    uint64_t bits() { s_ ^= s_ << 13, s_ ^= s_ >> 7, s_ ^= s_ << 17; return s_ * 0x2545F4914F6CDD1Dull; }
    uint32_t word() { return uint32_t(bits() >> 32); }
    uint32_t below(uint32_t n) { return uint32_t((uint64_t(word()) * n) >> 32); }

    uint32_t integer() {                                                // any size, runs of ones, small counts with either sign, equal halves
        const uint32_t w = word();
        switch (below(8)) {
            case 0: return w >> below(32);
            case 1: return 0u - (w >> below(32));
            case 2: return ~0u << below(32);
            case 3: return below(70);
            case 4: return 0u - below(70);
            case 5: return (w & 0xFFFF) * 0x10001u;
            case 6: return (w & 0x80008000u) + (below(3) - 1) * 0x10001u;
            default: return w;
        }
    }
    uint32_t single() {                                                 // of every kind, more of the ends of the range than there are
        const uint32_t fraction = below(4) ? word() & 0x7FFFFF : below(2) ? 0x7FFFFF >> below(23) << below(8) & 0x7FFFFF : 0x800000 >> below(24) & 0x7FFFFF;
        uint32_t exponent;
        switch (below(8)) {
            case 0: exponent = 0; break;
            case 1: exponent = 1 + below(4); break;
            case 2: exponent = 252 + below(4); break;
            case 3: exponent = below(256); break;
            default: exponent = 100 + below(56); break;
        }
        return (word() & 0x80000000u) | exponent << 23 | fraction;
    }
    uint64_t real() {                                                   // a double, in the same way
        const uint64_t f = bits() >> 12, fraction = below(4) ? f : below(2) ? f << below(52) & 0xFFFFFFFFFFFFFull : below(2) ? 0 : 0xFFFFFFFFFFFFFull;
        uint64_t exponent;
        switch (below(10)) {
            case 0: exponent = 0; break;
            case 1: exponent = 1 + below(4); break;
            case 2: exponent = 2043 + below(5); break;
            case 3: exponent = below(2048); break;
            case 4: exponent = 890 + below(12); break;                  // where singles end: frds
            case 5: exponent = 1148 + below(6); break;
            default: exponent = 990 + below(70); break;
        }
        return (bits() & 0x8000000000000000ull) | exponent << 52 | fraction;
    }
    SPURegister register_of(bool singles, bool doubles) {
        SPURegister r;
        if (doubles) for (uint64_t& x : r.u64) x = real();
        else for (uint32_t& x : r.u32) x = singles ? single() : integer();
        return r;
    }
private:
    uint64_t s_;
};

inline std::string hex(const SPURegister& r) {
    char text[40];
    std::snprintf(text, sizeof text, "%08X %08X %08X %08X", r.u32[3], r.u32[2], r.u32[1], r.u32[0]);
    return text;
}
inline bool same(const SPURegister& a, const SPURegister& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// One row through both. False, and a line for the first few: they differ.
inline bool agrees(const Case& c, const SPURegister& a, const SPURegister& b, const SPURegister& t, int32_t imm, const SPURegister& fpscr, int& said) {
    SPURegister r{}, f = fpscr;
    Quad want, want_f = reference::quad(fpscr);
    c.run(r, f, a, b, t, imm);
    c.want(want, want_f, reference::quad(a), reference::quad(b), reference::quad(t), imm);
    const SPURegister w = reference::reg(want), wf = reference::reg(want_f);
    if (same(r, w) && same(f, wf)) return true;
    if (said++ < 5) {
        std::printf("  %s: a %s, b %s, c %s, number %d, FPSCR %s\n    gives  %s, FPSCR %s\n    wanted %s, FPSCR %s\n", c.name(), hex(a).c_str(), hex(b).c_str(), hex(t).c_str(), int(imm), hex(fpscr).c_str(),
                    hex(r).c_str(), hex(f).c_str(), hex(w).c_str(), hex(wf).c_str());
    }
    return false;
}

}  // namespace nue::legacy::cell_spu::test
