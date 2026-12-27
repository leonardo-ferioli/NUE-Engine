// The vector loads and stores of these tests, each with a base register and without one.
#pragma once
#include "isa/isa.hpp"

#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kVectorMemoryCode = 0x00010000;
inline uint32_t vector_memory_function(size_t n) { return kVectorMemoryCode + uint32_t(n) * 8; }

inline std::vector<uint32_t> vector_memory_words() {
    using tool::Op;
    std::vector<uint32_t> words;
    for (size_t k = 1; k < size_t(Op::count); ++k) {
        const Op op = Op(k);
        if (tool::info(op).ext != tool::Ext::Altivec || tool::info(op).operands[2] != tool::Field::rB) continue;
        words.push_back(tool::encode(op, {3, 4, 5}));
        words.push_back(tool::encode(op, {3, 0, 5}));
    }
    // Hints: nothing happens.
    for (const Op op : {Op::dst, Op::dstst}) { words.push_back(tool::encode(op, {4, 5, 1})); words.push_back(tool::encode(op, {4, 5, 2}, tool::kT)); }
    words.push_back(tool::encode(Op::dss, {1, 0}));
    words.push_back(tool::encode(Op::dss, {0, 1}));
    return words;
}

}  // namespace nue::legacy::ppc::test
