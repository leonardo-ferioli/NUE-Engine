#include "a64/insn.hpp"

#include <fmt/format.h>

namespace nue::legacy::arm::tool::a64 {
namespace {
uint32_t index(uint32_t w) { return (w >> 10 & 15) | (w >> 18 & 0xFF0); }              // bits 29 to 22 and 13 to 10
}  // namespace

const Table& table() {
    static const Table t(by_precision({
#define INST(since, op, name, pattern) make_row(uint32_t(A64Op::op), Since::since, name, pattern),
#include "third_party/dynarmic/a64.inc"
#undef INST
    }, {"MOVI, MVNI, ORR, BIC (vector, immediate)", "FMOV (vector, immediate)", "Unallocated SIMD modified immediate"}), index, 4096);
    return t;
}

Insn decode(uint32_t offset, uint32_t word) {
    const Row* const row = table().find(word, Since::RCPC);
    return {offset, word, row && reserved(A64Op(row->op), word) ? nullptr : row};
}

int64_t Insn::target() const {
    switch (op()) {
        case A64Op::B_uncond: case A64Op::BL: return int64_t(offset) + signed_bits(25, 0) * 4;
        case A64Op::B_cond: case A64Op::CBZ: case A64Op::CBNZ: case A64Op::LDR_lit_gen: case A64Op::LDRSW_lit: case A64Op::PRFM_lit: case A64Op::LDR_lit_fpsimd:
            return int64_t(offset) + signed_bits(23, 5) * 4;
        case A64Op::TBZ: case A64Op::TBNZ: return int64_t(offset) + signed_bits(18, 5) * 4;
        case A64Op::ADR: return int64_t(offset) + (signed_bits(23, 5) * 4 | int64_t(bits(30, 29)));
        case A64Op::ADRP: return int64_t(offset & ~0xFFFu) + (signed_bits(23, 5) * 4 | int64_t(bits(30, 29))) * 4096;
        default: return kNoTarget;
    }
}
bool Insn::ends_flow() const {
    switch (op()) {
        case A64Op::B_uncond: case A64Op::BR: case A64Op::RET: case A64Op::BRK: case A64Op::UDF: case A64Op::UnallocatedEncoding: return true;
        default: return false;
    }
}
std::string format(const Insn& i) { return fmt::format("{:08x} {}", i.word, i.row ? i.row->name : "?"); }

}  // namespace nue::legacy::arm::tool::a64
