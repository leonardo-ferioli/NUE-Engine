// What the bit patterns of the table leave out: combinations of fields that ARM's manual calls unallocated. A word of data often matches a pattern and falls here, so
// the analysis and the emitter both see that it is no instruction. The rules were held against Capstone on 600,000 random words of these groups. The one place where
// NUE says more than Capstone: writes to a base register that also moves are instructions here, and the emitter refuses them by name (emit/memory.cpp).
//
// The rows of Advanced SIMD and floating point are not looked at: their emitters know their own.
#include "a64/insn.hpp"

#include <bit>

namespace nue::legacy::arm::tool::a64 {

// A run of ones, rotated, repeated over the register: the manual's DecodeBitMasks.
bool logical_immediate(uint32_t word, uint64_t& value) {
    const bool wide = word >> 31;
    const uint32_t n = word >> 22 & 1, immr = word >> 16 & 63, imms = word >> 10 & 63;
    const uint32_t sizes = n << 6 | (~imms & 63);
    if (sizes < 2) return false;
    const uint32_t size = 1u << (31 - uint32_t(std::countl_zero(sizes)));                          // of the piece that repeats: 2 to 64 bits
    const uint32_t ones = (imms & (size - 1)) + 1, turn = immr & (size - 1);
    if (ones == size || (!wide && size > 32)) return false;
    const uint64_t mask = size == 64 ? ~uint64_t(0) : (uint64_t(1) << size) - 1;
    uint64_t v = (uint64_t(1) << ones) - 1;
    if (turn) v = (v >> turn | v << (size - turn)) & mask;
    for (uint32_t w = size; w < 64; w *= 2) v |= v << w;
    value = wide ? v : v & 0xFFFFFFFF;
    return true;
}

bool reserved(A64Op op, uint32_t word) {
    const auto bit = [word](uint32_t n) { return bool(word >> n & 1); };
    const bool wide = bit(31);
    const uint32_t size = word >> 30;
    switch (op) {
        case A64Op::ADD_imm: case A64Op::ADDS_imm: case A64Op::SUB_imm: case A64Op::SUBS_imm: return bit(23);                      // shifts by 24 and 36
        case A64Op::AND_imm: case A64Op::ORR_imm: case A64Op::EOR_imm: case A64Op::ANDS_imm: { uint64_t v; return !logical_immediate(word, v); }
        case A64Op::MOVN: case A64Op::MOVZ: case A64Op::MOVK: return !wide && bit(22);
        case A64Op::SBFM: case A64Op::BFM: case A64Op::UBFM: return bit(22) != wide || (!wide && (bit(21) || bit(15)));
        case A64Op::EXTR: return bit(22) != wide || (!wide && bit(15));
        case A64Op::AND_shift: case A64Op::BIC_shift: case A64Op::ORR_shift: case A64Op::ORN_shift: case A64Op::EOR_shift: case A64Op::EON: case A64Op::ANDS_shift: case A64Op::BICS:
            return !wide && bit(15);
        case A64Op::ADD_shift: case A64Op::ADDS_shift: case A64Op::SUB_shift: case A64Op::SUBS_shift: return (word >> 22 & 3) == 3 || (!wide && bit(15));
        case A64Op::ADD_ext: case A64Op::ADDS_ext: case A64Op::SUB_ext: case A64Op::SUBS_ext: return (word >> 10 & 7) > 4;
        case A64Op::CRC32: case A64Op::CRC32C: return ((word >> 10 & 3) == 3) != wide;
        case A64Op::REV: return !wide && bit(10);

        case A64Op::LDR_lit_fpsimd: case A64Op::STNP_LDNP_fpsimd: case A64Op::STP_LDP_fpsimd: return size == 3;
        case A64Op::STP_LDP_gen: return size == 3 || (size == 1 && !bit(22));                                                     // the store beside ldpsw is of ARMv8.5
        case A64Op::STUR_fpsimd: case A64Op::LDUR_fpsimd: case A64Op::STR_imm_fpsimd_1: case A64Op::STR_imm_fpsimd_2: case A64Op::LDR_imm_fpsimd_1: case A64Op::LDR_imm_fpsimd_2:
            return bit(23) && size != 0;
        case A64Op::STR_reg_fpsimd: case A64Op::LDR_reg_fpsimd: return !bit(14) || (bit(23) && size != 0);
        case A64Op::STRx_reg: return !bit(14);
        case A64Op::LDRx_reg: return !bit(14) || (bit(23) && size >= 2);
        case A64Op::CASP: return bit(16) || bit(0);                                                                               // pairs begin at an even register
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
