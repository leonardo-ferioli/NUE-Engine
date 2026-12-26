// Packed float and double instructions (src/legacy/x64/recomp/emit_sse_packed_float.cpp). Package x64-emit-sse-float adds the rest.
#include "cases.hpp"

namespace nue::x64test {

void add_cases(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ANDPS, ZYDIS_MNEMONIC_ANDNPS, ZYDIS_MNEMONIC_ORPS, ZYDIS_MNEMONIC_XORPS}) {
        c.add(m, {xmm(0), xmm(1)});
        c.add(m, {xmm(9), xmm(9)});
        c.add(m, {xmm(3), data(16)});
    }
    const CaseOptions floats{.float_bytes = 4};
    c.add(ZYDIS_MNEMONIC_ADDPS, {xmm(0), xmm(1)}, floats);
    c.add(ZYDIS_MNEMONIC_ADDPS, {xmm(12), data(16)}, floats);
    for (const int64_t i : {0x00, 0x1B, 0x4E, 0xE4, 0xFF}) { c.add(ZYDIS_MNEMONIC_SHUFPS, {xmm(2), xmm(5), imm(i)}); c.add(ZYDIS_MNEMONIC_SHUFPS, {xmm(8), data(16), imm(i)}); }
    c.add(ZYDIS_MNEMONIC_SHUFPS, {xmm(4), xmm(4), imm(0x93)});
}

}  // namespace nue::x64test
