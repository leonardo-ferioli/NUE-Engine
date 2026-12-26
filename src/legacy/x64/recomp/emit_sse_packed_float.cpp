// Packed float and double instructions, SSE to SSE4.1 (emit_sse_packed.cpp). Helpers: include/nue_legacy/x64/x64_sse_packed_float.h. Package x64-emit-sse-float: what is here is
// the beginning, one instruction or two of each shape.
#include "packed.h"

namespace nue::x64recomp {

void register_sse_packed_float(Registry& r) {
    using S = LaneShape;
    register_lane_ops(r, {
        {ZYDIS_MNEMONIC_ANDPS, ZYDIS_MNEMONIC_VANDPS, "x64_andps", S::Binary},
        {ZYDIS_MNEMONIC_ANDNPS, ZYDIS_MNEMONIC_VANDNPS, "x64_andnps", S::Binary},
        {ZYDIS_MNEMONIC_ORPS, ZYDIS_MNEMONIC_VORPS, "x64_orps", S::Binary},
        {ZYDIS_MNEMONIC_XORPS, ZYDIS_MNEMONIC_VXORPS, "x64_xorps", S::Binary},
        {ZYDIS_MNEMONIC_SHUFPS, ZYDIS_MNEMONIC_VSHUFPS, "x64_shufps", S::BinaryImm},
        {ZYDIS_MNEMONIC_ADDPS, ZYDIS_MNEMONIC_VADDPS, "x64_addps", S::Binary},
    });
}

}  // namespace nue::x64recomp
