// Packed integer instructions, SSE2 to SSE4.2 (emit_sse_packed.cpp). Helpers: include/nue_legacy/x64/x64_sse_packed_integer.h. Package x64-emit-sse-integer: what is here is the
// beginning, one instruction or two of each shape. The MMX forms of the same mnemonics are emit_mmx.cpp's.
#include "packed.h"

namespace nue::x64recomp {

void register_sse_packed_integer(Registry& r) {
    using S = LaneShape;
    register_lane_ops(r, {
        {ZYDIS_MNEMONIC_PAND, ZYDIS_MNEMONIC_VPAND, "x64_pand", S::Binary},
        {ZYDIS_MNEMONIC_PANDN, ZYDIS_MNEMONIC_VPANDN, "x64_pandn", S::Binary},
        {ZYDIS_MNEMONIC_POR, ZYDIS_MNEMONIC_VPOR, "x64_por", S::Binary},
        {ZYDIS_MNEMONIC_PXOR, ZYDIS_MNEMONIC_VPXOR, "x64_pxor", S::Binary},
        {ZYDIS_MNEMONIC_PSHUFD, ZYDIS_MNEMONIC_VPSHUFD, "x64_pshufd", S::UnaryImm},
        {ZYDIS_MNEMONIC_PALIGNR, ZYDIS_MNEMONIC_VPALIGNR, "x64_palignr", S::BinaryImm},
        {ZYDIS_MNEMONIC_PSLLD, ZYDIS_MNEMONIC_VPSLLD, "x64_pslld", S::Binary},
        {ZYDIS_MNEMONIC_PSLLD, ZYDIS_MNEMONIC_VPSLLD, "x64_pslld_imm", S::ShiftImm},
        {ZYDIS_MNEMONIC_PSRLDQ, ZYDIS_MNEMONIC_VPSRLDQ, "x64_psrldq", S::ShiftImm},
    });
}

}  // namespace nue::x64recomp
