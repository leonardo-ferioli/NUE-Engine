// The vector instructions of these tests, for the program that writes the guest and for the ones that run it. Each word becomes a function of two: itself and blr.
// The list comes from the recompiler's table, so an instruction nobody thought of is in it.
#pragma once
#include "isa/isa.hpp"

#include <string_view>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kVectorCode = 0x00010000;
inline uint32_t vector_function(size_t n) { return kVectorCode + uint32_t(n) * 8; }

struct Registers { int d = 3, a = 4, b = 5, c = 6; };

inline bool has_field(tool::Op op, tool::Field field) {
    for (const tool::Field f : tool::info(op).operands) if (f == field) return true;
    return false;
}
// Makes a vector out of vectors and a number: not a load or a store, not a hint, and it does not work on VSCR.
inline bool computes(tool::Op op) {
    using tool::Op;
    return tool::info(op).ext == tool::Ext::Altivec && has_field(op, tool::Field::vD) && !has_field(op, tool::Field::rB) && op != Op::mfvscr;
}
inline bool has_number(tool::Op op) { return has_field(op, tool::Field::vuimm) || has_field(op, tool::Field::vsimm) || has_field(op, tool::Field::SHB); }
inline bool has_record(tool::Op op) { return tool::info(op).modifiers & tool::kRcAv; }
inline bool on_floats(tool::Op op) {
    const std::string_view name = tool::info(op).name;
    return name.ends_with("fp") || name.starts_with("vrfi") || name.starts_with("vct") || name.starts_with("vcf");
}

inline uint32_t vector_word(tool::Op op, const Registers& r, int number = 0, bool record = false) {
    using tool::Field;
    int32_t x[4] = {};
    size_t n = 0;
    for (const Field f : tool::info(op).operands) {
        if (f == Field::none || n == 4) break;
        x[n++] = f == Field::vD ? r.d : f == Field::vA ? r.a : f == Field::vB ? r.b : f == Field::vC ? r.c : number;
    }
    const uint32_t modifiers = record ? uint32_t(tool::kRcAv) : 0u;
    return n == 2 ? tool::encode(op, {x[0], x[1]}, modifiers) : n == 3 ? tool::encode(op, {x[0], x[1], x[2]}, modifiers) : tool::encode(op, {x[0], x[1], x[2], x[3]}, modifiers);
}

inline std::vector<uint32_t> vector_words() {
    using tool::Field;
    using tool::Op;
    std::vector<uint32_t> words;
    for (size_t k = 1; k < size_t(Op::count); ++k) {
        const Op op = Op(k);
        if (!computes(op)) continue;
        if (has_number(op)) {
            const int first = has_field(op, Field::vsimm) ? -16 : 0, last = has_field(op, Field::SHB) ? 15 : first + 31;
            for (int number = first; number <= last; ++number) words.push_back(vector_word(op, {}, number));
        } else words.push_back(vector_word(op, {}));
        if (has_record(op)) words.push_back(vector_word(op, {}, 0, true));
        // The result over each of the operands, and one register for all.
        const int number = has_number(op) ? 5 : 0;
        if (has_field(op, Field::vA)) words.push_back(vector_word(op, {4, 4, 5, 6}, number));
        if (has_field(op, Field::vB)) words.push_back(vector_word(op, {5, 4, 5, 6}, number, has_record(op)));
        if (has_field(op, Field::vC)) words.push_back(vector_word(op, {6, 4, 5, 6}, number));
        if (has_field(op, Field::vA)) words.push_back(vector_word(op, {3, 3, 3, 3}, number));
        if (has_field(op, Field::vA)) words.push_back(vector_word(op, {3, 4, 4, 4}, number));
    }
    words.push_back(vector_word(Op::vsubuwm, {31, 0, 30, 0}));          // the ends of the file, and v0 is a register like any other
    words.push_back(vector_word(Op::vperm, {0, 31, 0, 30}));
    return words;
}

}  // namespace nue::legacy::ppc::test
