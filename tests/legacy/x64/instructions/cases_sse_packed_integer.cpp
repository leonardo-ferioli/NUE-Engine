// Packed integer instructions (src/legacy/x64/recomp/emit_sse_packed_integer.cpp). Package x64-emit-sse-integer adds the rest.
#include "cases.hpp"

namespace nue::x64test {

void add_cases(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PAND, ZYDIS_MNEMONIC_PANDN, ZYDIS_MNEMONIC_POR, ZYDIS_MNEMONIC_PXOR, ZYDIS_MNEMONIC_PSLLD}) {
        c.add(m, {xmm(0), xmm(1)});
        c.add(m, {xmm(9), xmm(9)});
        c.add(m, {xmm(3), data(16)});
    }
    for (const int64_t i : {0, 1, 4, 15, 16, 17, 31, 32, 255}) {
        c.add(ZYDIS_MNEMONIC_PALIGNR, {xmm(2), xmm(5), imm(i)});
        c.add(ZYDIS_MNEMONIC_PSRLDQ, {xmm(7), imm(i)});
        c.add(ZYDIS_MNEMONIC_PSLLD, {xmm(14), imm(i)});
        c.add(ZYDIS_MNEMONIC_PSHUFD, {xmm(1), xmm(10), imm(i)});
    }
    c.add(ZYDIS_MNEMONIC_PALIGNR, {xmm(6), xmm(6), imm(5)});
    c.add(ZYDIS_MNEMONIC_PSHUFD, {xmm(6), data(16), imm(0x1B)});
}

}  // namespace nue::x64test
