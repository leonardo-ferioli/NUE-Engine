// What each scalar floating-point instruction does to the registers, written from the architecture's definitions on the arithmetic of soft.hpp, with what was measured
// on the consoles where they go beyond it. README.md of this folder names the sources.
#pragma once
#include "float/church.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::ppc::test {

struct Floats {
    uint64_t f[32][2] = {};                                             // on the Cell the second half is not there and stays 0
    uint32_t cr = 0, fpscr = 0;
    uint32_t field(uint32_t n) const { return cr >> (28 - 4 * n) & 15; }
    void set_field(uint32_t n, uint32_t v) { cr = (cr & ~(15u << (28 - 4 * n))) | v << (28 - 4 * n); }
};

// ---- FPSCR, bit by bit. Bit 0 is the highest one.
enum StatusBit : uint32_t { kFX = 0, kFEX = 1, kVX = 2, kOX = 3, kUX = 4, kZX = 5, kXX = 6, kVXSNAN = 7, kVXVC = 12, kReserved = 20, kVXSOFT = 21, kVXCVI = 23, kVE = 24, kNI = 29 };
inline uint32_t status_bit(uint32_t n) { return 0x80000000u >> n; }
inline bool is_invalid_bit(uint32_t n) { return (n >= kVXSNAN && n <= kVXVC) || (n >= kVXSOFT && n <= kVXCVI); }
inline bool is_exception_bit(uint32_t n) { return (n >= kOX && n <= kXX) || is_invalid_bit(n); }
inline uint32_t summed_up(uint32_t v, bool cell) {                      // FEX and VX say what the others are; nobody writes them
    v &= ~(status_bit(kFEX) | status_bit(kVX) | status_bit(kReserved));
    if (cell) v &= ~status_bit(kNI);
    for (uint32_t n = 0; n < 32; ++n) if (is_invalid_bit(n) && v & status_bit(n)) v |= status_bit(kVX);
    constexpr uint32_t pairs[5][2] = {{kVX, kVE}, {kOX, 25}, {kUX, 26}, {kZX, 27}, {kXX, 28}};
    for (const auto& p : pairs) if (v & status_bit(p[0]) && v & status_bit(p[1])) v |= status_bit(kFEX);
    return v;
}

// How the register that an instruction writes is to be compared. Without exact_single the README promises less than the console's bits in some places.
enum class Match : uint8_t { Bits, AnyNaN, Nothing };

class FloatModel {
public:
    FloatModel(Floats& state, bool cell, bool exact) : s(state), cell_(cell), exact_(exact) {}
    Match match = Match::Bits;

    bool run(const tool::Insn& i) {
        using tool::Op;
        d_ = i.rd();
        a_ = s.f[i.ra()][0];
        b_ = s.f[i.rb()][0];
        c_ = s.f[i.rc()][0];
        const uint32_t mode = s.fpscr & 3;
        soft_.mode = int(mode);
        soft_.flush = !cell_ && s.fpscr & status_bit(kNI);
        soft_.cut_factor = soft_.single = soft_.edge = false;
        switch (i.op) {
            case Op::fadd: result(soft_.add(a_, b_)); break;
            case Op::fsub: result(subtract()); break;
            case Op::fmul: result(soft_.multiply(a_, c_)); break;
            case Op::fdiv: result(soft_.divide(a_, b_)); break;
            case Op::fsqrt: result(soft_.root(b_)); break;
            case Op::fmadd: result(soft_.multiply_add(a_, c_, b_, false)); break;
            case Op::fmsub: result(soft_.multiply_add(a_, c_, b_, true)); break;
            case Op::fnmadd: result(negative(soft_.multiply_add(a_, c_, b_, false))); break;
            case Op::fnmsub: result(negative(soft_.multiply_add(a_, c_, b_, true))); break;

            case Op::fadds: if (begin_single(a_, b_, 0, false)) result(soft_.add(a_, b_)); break;
            case Op::fsubs: if (begin_single(a_, b_, 0, false)) result(subtract()); break;
            case Op::fmuls: if (begin_single(a_, 0, c_, false)) result(soft_.multiply(a_, c_)); break;
            case Op::fmadds: if (begin_single(a_, b_, c_, true)) result(soft_.multiply_add(a_, c_, b_, false)); break;
            case Op::fmsubs: if (begin_single(a_, b_, c_, true)) result(soft_.multiply_add(a_, c_, b_, true)); break;
            case Op::fnmadds: if (begin_single(a_, b_, c_, true)) result(negative(soft_.multiply_add(a_, c_, b_, false))); break;
            case Op::fnmsubs: if (begin_single(a_, b_, c_, true)) result(negative(soft_.multiply_add(a_, c_, b_, true))); break;
            case Op::fdivs:                                             // the Cell divides a number that no single reaches as a double
                soft_.single = !(cell_ && exact_ && (wide(a_) || wide(b_)) && !is_nan(a_) && !is_nan(b_));
                if (!exact_ && !(is_single(a_) && is_single(b_))) match = Match::Nothing;
                result(soft_.divide(a_, b_));
                break;
            case Op::fsqrts:
                soft_.single = true;
                if (!exact_ && !is_single(b_)) match = Match::Nothing;
                result(soft_.root(b_));
                break;
            case Op::frsp: soft_.single = true; result(soft_.round(b_), false); break;

            case Op::fres:
                if (cell_) return false;                                // known results only: run.cpp
                soft_.single = true;
                result(fres(), false);
                break;
            case Op::frsqrte:
                if (cell_) return false;
                result(church_frsqrte(b_), false);
                break;

            case Op::fctiw: word(soft_integer(b_, 32, int(mode))); break;
            case Op::fctiwz: word(soft_integer(b_, 32, 1)); break;
            case Op::fctid: s.f[d_][0] = uint64_t(soft_integer(b_, 64, int(mode))); break;
            case Op::fctidz: s.f[d_][0] = uint64_t(soft_integer(b_, 64, 1)); break;
            case Op::fcfid: s.f[d_][0] = soft_from_integer(int64_t(b_), int(mode)); break;
            case Op::fmr: s.f[d_][0] = b_; break;
            case Op::fneg: s.f[d_][0] = b_ ^ kSign; break;
            case Op::fabs: s.f[d_][0] = b_ & ~kSign; break;
            case Op::fnabs: s.f[d_][0] = b_ | kSign; break;
            case Op::fsel: s.f[d_][0] = soft_compare(a_, 0) & 6 ? c_ : b_; break;
            case Op::fcmpu:
            case Op::fcmpo: s.set_field(i.crfd(), soft_compare(a_, b_)); return true;

            case Op::mffs: s.f[d_][0] = (cell_ ? 0 : 0xFFF8000000000000ull) | s.fpscr; break;
            case Op::mtfsf:
                for (uint32_t n = 0; n < 32; ++n) if (i.bits(7, 15) & 0x80u >> n / 4) put(n, b_ >> (31 - n) & 1);
                break;
            case Op::mtfsfi: for (uint32_t n = 0; n < 4; ++n) put(i.crfd() * 4 + n, i.bits(16, 20) >> (3 - n) & 1); break;
            case Op::mtfsb0: put(d_, 0); break;
            case Op::mtfsb1:
                if (is_exception_bit(d_) && !(s.fpscr & status_bit(d_))) put(kFX, 1);
                put(d_, 1);
                break;
            case Op::mcrfs:
                s.set_field(i.crfd(), s.fpscr >> (28 - 4 * i.crfs()) & 15);
                for (uint32_t n = i.crfs() * 4; n < i.crfs() * 4 + 4; ++n) if (n == kFX || is_exception_bit(n)) put(n, 0);
                s.fpscr = summed_up(s.fpscr, cell_);
                return true;
            default: return false;
        }
        s.fpscr = summed_up(s.fpscr, cell_);
        if (i.record()) s.set_field(1, s.fpscr >> 28);
        return true;
    }

private:
    static uint64_t negative(uint64_t v) { return is_nan(v) ? v : v ^ kSign; }
    static bool wide(uint64_t d) { return (d & ~kSign) >= 0x47F0000000000000ull && (d & ~kSign) < kInfinity; }
    uint64_t subtract() { return soft_.add(a_, is_nan(b_) ? b_ : b_ ^ kSign); }
    void put(uint32_t n, uint64_t v) { s.fpscr = (s.fpscr & ~status_bit(n)) | (v ? status_bit(n) : 0); }
    void word(int64_t v) {
        const uint64_t above = v == 0 && b_ >> 63 && !is_nan(b_) ? 0xFFF80001ull : 0xFFF80000ull;
        s.f[d_][0] = cell_ ? uint64_t(v) : above << 32 | uint32_t(v);
    }
    // One rounding of single-precision instructions. False when the result is there already.
    bool begin_single(uint64_t a, uint64_t b, uint64_t c, bool once) {
        soft_.single = true;
        soft_.cut_factor = exact_ && !cell_;
        if (exact_ && cell_ && (wide(a) || wide(b) || wide(c))) { result(soft_.nan({a, b, c})); return false; }
        if (!exact_ && !once && !(is_single(a) && is_single(b) && is_single(c))) match = Match::Nothing;
        return true;
    }
    uint64_t fres() {
        const uint64_t e = b_ >> 52 & 0x7FF, sign = b_ & kSign;
        uint64_t r;
        if (is_nan(b_)) r = b_ | 0x0008000000000000ull;
        else if (e < 874 && b_ & ~kSign) r = sign | 0x47EFFFFFE0000000ull;      // under every single
        else if (e > 1150 && e != 0x7FF) r = sign;                              // above every single
        else {
            Soft cut;                                                           // stfs cuts what the single has no place for
            cut.single = true;
            cut.mode = 1;
            r = from_word(church_fres(to_word(cut.round(b_))));
        }
        return soft_.flush && r & ~kSign && (r & ~kSign) < 0x3810000000000000ull ? sign : r;
    }
    static uint32_t to_word(uint64_t d) {                                       // of a double that is a single
        const Parts p = parts(d);
        const uint32_t sign = p.negative ? 0x80000000u : 0;
        if (is_infinite(d)) return sign | 0x7F800000u;
        if (p.m == 0) return sign;
        const int e = p.exponent + 52;                                          // 2^e <= |d|
        return e < -126 ? sign | uint32_t(p.m >> (-149 - p.exponent)) : sign | uint32_t(e + 127) << 23 | (uint32_t(p.m >> 29) & 0x7FFFFF);
    }
    static uint64_t from_word(uint32_t w) {
        const uint64_t sign = uint64_t(w & 0x80000000u) << 32, m = w & 0x7FFFFF;
        const int e = int(w >> 23 & 0xFF);
        if (e == 255) return sign | kInfinity | m << 29;
        if (e) return sign | uint64_t(e + 896) << 52 | m << 29;
        if (m == 0) return sign;
        const int up = __builtin_clzll(m) - 40;                                 // bits that are missing to 24
        return sign | uint64_t(897 - up) << 52 | (m << up & 0x7FFFFF) << 29;
    }
    // `computed`: by the host's arithmetic, whose NaNs are its own unless exact_single is on.
    void result(uint64_t v, bool computed = true) {
        s.f[d_][0] = v;
        if (soft_.single && !cell_) s.f[d_][1] = v;
        if (soft_.edge && !(exact_ && soft_.single)) match = Match::Nothing;
        else if (computed && !exact_ && is_nan(v) && match == Match::Bits) match = Match::AnyNaN;
    }

    Floats& s;
    bool cell_, exact_;
    uint32_t d_ = 0;
    uint64_t a_ = 0, b_ = 0, c_ = 0;
    Soft soft_;
};

}  // namespace nue::legacy::ppc::test
