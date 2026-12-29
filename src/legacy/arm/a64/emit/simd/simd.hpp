// What the groups of Advanced SIMD share: how an instruction is recognised, the text of arrangements and registers, and the table that most groups are: a row for each
// instruction whose lanes have nothing to do with each other.
#pragma once
#include "a64/emit/writer.hpp"

#include <span>

namespace nue::legacy::arm::tool::a64::simd {

// An instruction by its name in the table of rows. The table has no row yet for some that this processor has (README.md lists them): those stand here by the pattern of
// their word, as the table writes it, and are found with or without a row.
struct Key {
    A64Op op = A64Op::UnallocatedEncoding;
    uint32_t mask = 0, value = 0;
    constexpr Key() = default;
    constexpr Key(A64Op name) : op(name) {}
    consteval Key(const char (&pattern)[33]) {
        for (int k = 0; k < 32; ++k) {
            mask = mask << 1 | uint32_t(pattern[k] == '0' || pattern[k] == '1');
            value = value << 1 | uint32_t(pattern[k] == '1');
        }
    }
    bool is(const Insn& i) const { return mask ? (i.word & mask) == value : op != A64Op::UnallocatedEncoding && i.is(op); }
};

// ---- the fields that nearly every instruction has
inline uint32_t rd(const Insn& i) { return i.bits(4, 0); }
inline uint32_t rn(const Insn& i) { return i.bits(9, 5); }
inline uint32_t rm(const Insn& i) { return i.bits(20, 16); }
inline bool full(const Insn& i) { return i.bits(30, 30); }                                   // Q: 128 bits, and in the forms that widen and narrow the upper half
inline bool one_lane(const Insn& i) { return i.bits(28, 28); }                                // the scalar forms; not of the loads, the permutes' neighbours and crypto

// ---- text
inline std::string v(uint32_t n) { return fmt::format("c.v[{}]", n & 31); }
inline std::string half(bool upper, uint32_t n) { return upper ? fmt::format("a64_high(c.v[{}])", n) : v(n); }      // the operand of a form that takes 64 bits of it
inline std::string kind(bool sign, uint32_t size) { return fmt::format("{}{}_t", sign ? "int" : "uint", 8u << size); }
inline uint32_t lanes(const Insn& i, uint32_t size) { return one_lane(i) ? 1 : (full(i) ? 16 : 8) >> size; }
inline std::string shape(bool sign, uint32_t size, uint32_t count) { return fmt::format("<{}, {}>", kind(sign, size), count); }
inline std::string shape(const Insn& i, bool sign, uint32_t size) { return shape(sign, size, lanes(i, size)); }
inline std::string number_shape(const Insn& i, bool wide) { return fmt::format("<{}, {}>", wide ? "double" : "float", lanes(i, wide ? 3 : 2)); }
inline void narrowed(Writer& w, const Insn& i, const std::string& value) {                   // the forms with a 2 keep the lower half and fill the upper one
    if (full(i) && !one_lane(i)) w.line("c.v[{0}] = a64_join(c.v[{0}], {1});", rd(i), value);
    else w.line("c.v[{}] = {};", rd(i), value);
}

// ---- why something is refused
inline constexpr const char* kNoSize = "it has no lanes of this size";
inline constexpr const char* kNoPair = "one lane of 64 bits, which the manual keeps for later";
inline constexpr const char* kNoHalves = "arithmetic with halves came with ARMv8.2, and this processor has none";
inline constexpr const char* kLater = "it came with a later processor";
inline constexpr const char* kReserved = "a combination of fields that the manual keeps for later";

// ---- instructions that do the same to every lane: a64_<name><type, lanes>(operands)
enum class Operands : uint8_t { N, NM, DN, DNM, NZero, ZeroN };                               // in the order in which the function takes them
enum : uint8_t { k8 = 1, k16 = 2, k32 = 4, k64 = 8, kNot64 = 7, kAll = 15 };                  // sizes of lanes
struct Lanes {
    Key scalar, vector;
    const char* name;
    bool sign;                                                                                // of the type; sums and the like need none
    Operands operands;
    uint8_t sizes;                                                                            // of the vector form
    uint8_t scalar_sizes = 0;
    bool context = false;                                                                     // it sets QC
};
bool emit_lanes(Writer& w, const Insn& i, std::span<const Lanes> table);
// Of the shifts by a number: immh:immb holds the size of a lane, by its highest bit, and the number.
struct Shift { uint32_t size, left, right; };
inline Shift shift(const Insn& i) {
    const uint32_t field = i.bits(22, 16), size = field < 16 ? 0 : field < 32 ? 1 : field < 64 ? 2 : 3;
    return {size, field - (8u << size), (16u << size) - field};
}

// ---- the groups, in the order in which simd.cpp asks them. Each says whether the instruction was one of its own
bool emit_structures(Writer& w, const Insn& i);         // structure.cpp: ld1 to ld4, st1 to st4, ld1r to ld4r
bool emit_moves(Writer& w, const Insn& i);              // move.cpp: dup, ins, umov, smov, ext, zip, uzp, trn, rev
bool emit_immediates(Writer& w, const Insn& i);         // immediate.cpp: movi, mvni, fmov, orr, bic
bool emit_bits(Writer& w, const Insn& i);               // compare.cpp: comparisons, and, orr, bsl and the like
bool emit_integers(Writer& w, const Insn& i);           // integer.cpp: arithmetic in lanes of one size
bool emit_shifts(Writer& w, const Insn& i);             // shift.cpp: by a number and by a register
bool emit_widening(Writer& w, const Insn& i);           // wide.cpp: to lanes of twice the size and of half the size
bool emit_saturating(Writer& w, const Insn& i);         // saturate.cpp: everything that sets QC
bool emit_numbers(Writer& w, const Insn& i);            // number.cpp: floating point
bool emit_conversions(Writer& w, const Insn& i);        // convert.cpp: between numbers, integers and sizes
bool emit_elements(Writer& w, const Insn& i);           // element.cpp: products by one lane
bool emit_across(Writer& w, const Insn& i);             // across.cpp: a whole register in one lane
bool emit_tables(Writer& w, const Insn& i);             // table.cpp: tbl, tbx
bool emit_crypto(Writer& w, const Insn& i);             // crypto.cpp: aes, sha1, sha256
bool emit_absent(Writer& w, const Insn& i);             // absent.cpp: rows of the table that this processor has not got

}  // namespace nue::legacy::arm::tool::a64::simd
