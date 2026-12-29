// Random programs: the numbers, and one instruction of any kind that computes.
#pragma once
#include "spu_asm.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::cell_spu::test {

class Random {                                      // the same on every host
public:
    explicit Random(uint32_t seed) : v_(seed * 0x9E3779B9u | 1) {}
    uint32_t next() { v_ ^= v_ << 13, v_ ^= v_ >> 17, v_ ^= v_ << 5; return v_ * 0x2545F491u; }
    uint32_t below(uint32_t n) { return uint32_t(uint64_t(next()) * n >> 32); }
    bool one_in(uint32_t n) { return below(n) == 0; }
    template <class T> const T& of(const std::vector<T>& all) { return all[below(uint32_t(all.size()))]; }
private:
    uint32_t v_;
};

// The instructions whose result is made of registers and a number. fscrrd and fscrwr are among them only when asked for.
inline std::vector<Op> computing(bool fpscr) {
    using isa::Shape;
    std::vector<Op> all;
    for (size_t n = 1; n < isa::kOps; ++n) {
        switch (isa::info(Op(n)).shape) {
            case Shape::TAB: case Shape::TABT: case Shape::TABC: case Shape::TA: case Shape::TAI: case Shape::TAO: case Shape::TAN: case Shape::TAM: case Shape::TAF: case Shape::TAS: case Shape::TI:
            case Shape::TU: case Shape::TTU: case Shape::TABX: case Shape::TABTX: case Shape::TAX: all.push_back(Op(n)); break;
            case Shape::FR: case Shape::FW: if (fpscr) all.push_back(Op(n)); break;
            default: break;
        }
    }
    return all;
}
// One of them, with registers from `lowest` on. Any number is a number the instruction can have, so the fields may be anything; only bits that have to be 0 are left alone.
inline uint32_t random_instruction(Random& random, Op op, uint32_t lowest, uint32_t registers) {
    isa::Insn n;
    const auto any = [&] { return uint8_t(lowest + random.below(registers)); };
    n.op = op;
    n.rt = any(), n.ra = any(), n.rb = any(), n.rc = any();
    if (isa::info(op).format != isa::Format::RR) n.imm = int32_t(random.next());
    uint32_t word = isa::encode(n);
    // The number that no assembler writes: conversions of what is too large for it. ops/float_exact.h says what is not known about them.
    if (const isa::Insn is = isa::decode(word); (isa::info(op).shape == isa::Shape::TAS) && is.imm <= 14) n.imm = 100 + int32_t(random.below(74)), word = isa::encode(n);
    return word;
}

}  // namespace nue::legacy::cell_spu::test
