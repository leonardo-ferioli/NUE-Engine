// The atomic family (src/legacy/x64/recomp/emit_atomic.cpp): everything with the lock prefix, xchg with memory, and cmpxchg, xadd, cmpxchg8b and cmpxchg16b with and
// without it. One thread: what the results and the flags are. Several threads, bit offsets outside the operand, and comparisons that hold: test_atomic.cpp.
#include "cases.hpp"

namespace nue::x64test {

void add_cases(Cases& c) {
    CaseOptions lock;
    lock.prefixes = ZYDIS_ATTRIB_HAS_LOCK;
    const Operand ah = reg(ZYDIS_REGISTER_AH), dh = reg(ZYDIS_REGISTER_DH);
    // Displacement 0x41 and 0x45: not aligned, inside 8 bytes or across them, never across 64: some systems punish that with a pause of milliseconds.
    for (const unsigned bits : {8u, 16u, 32u, 64u}) {
        const unsigned bytes = bits / 8;
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_ADD, ZYDIS_MNEMONIC_ADC, ZYDIS_MNEMONIC_SUB, ZYDIS_MNEMONIC_SBB, ZYDIS_MNEMONIC_AND, ZYDIS_MNEMONIC_OR, ZYDIS_MNEMONIC_XOR}) {
            c.add(m, {data(bytes), gpr(bits, 2)}, lock);
            c.add(m, {data(bytes, 0x41), gpr(bits, 9)}, lock);
            c.add(m, {data(bytes, 0x45), gpr(bits, 0)}, lock);
            c.add(m, {data_indexed(bytes, 4), gpr(bits, 13)}, lock);
            c.add(m, {data(bytes), imm(0x35)}, lock);
            c.add(m, {data(bytes), imm(-1)}, lock);
        }
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_INC, ZYDIS_MNEMONIC_DEC, ZYDIS_MNEMONIC_NEG, ZYDIS_MNEMONIC_NOT}) {
            c.add(m, {data(bytes)}, lock);
            c.add(m, {data(bytes, 0x41)}, lock);
            c.add(m, {data_indexed(bytes, 8)}, lock);
        }
        for (const CaseOptions& options : {CaseOptions{}, lock}) {
            c.add(ZYDIS_MNEMONIC_XCHG, {data(bytes), gpr(bits, 1)}, options);
            c.add(ZYDIS_MNEMONIC_XCHG, {data(bytes, 0x45), gpr(bits, 10)}, options);
            c.add(ZYDIS_MNEMONIC_XCHG, {data_indexed(bytes, 8), gpr(bits, 12)}, options);         // the register is part of the address
            c.add(ZYDIS_MNEMONIC_XADD, {data(bytes), gpr(bits, 1)}, options);
            c.add(ZYDIS_MNEMONIC_XADD, {data(bytes, 0x45), gpr(bits, 10)}, options);
            c.add(ZYDIS_MNEMONIC_XADD, {data_indexed(bytes, 8), gpr(bits, 12)}, options);
            c.add(ZYDIS_MNEMONIC_CMPXCHG, {data(bytes), gpr(bits, 2)}, options);
            c.add(ZYDIS_MNEMONIC_CMPXCHG, {data(bytes, 0x41), gpr(bits, 8)}, options);
            c.add(ZYDIS_MNEMONIC_CMPXCHG, {data_indexed(bytes, 4), gpr(bits, 0)}, options);       // the accumulator is also what would be stored
        }
        c.add(ZYDIS_MNEMONIC_XADD, {gpr(bits, 0), gpr(bits, 1)});
        c.add(ZYDIS_MNEMONIC_XADD, {gpr(bits, 11), gpr(bits, 11)});
        c.add(ZYDIS_MNEMONIC_CMPXCHG, {gpr(bits, 2), gpr(bits, 1)});           // rdx is 0 or -1 half of the time, and rax often enough
        c.add(ZYDIS_MNEMONIC_CMPXCHG, {gpr(bits, 9), gpr(bits, 14)});
        c.add(ZYDIS_MNEMONIC_CMPXCHG, {gpr(bits, 0), gpr(bits, 1)});           // always equal
        c.add(ZYDIS_MNEMONIC_CMPXCHG, {gpr(bits, 1), gpr(bits, 1)});
    }
    c.add(ZYDIS_MNEMONIC_ADD, {data(1), ah}, lock);
    c.add(ZYDIS_MNEMONIC_XCHG, {data(1), dh});
    c.add(ZYDIS_MNEMONIC_XADD, {ah, dh});
    c.add(ZYDIS_MNEMONIC_XADD, {data(1), ah}, lock);
    c.add(ZYDIS_MNEMONIC_CMPXCHG, {ah, gpr(8, 1)});
    c.add(ZYDIS_MNEMONIC_CMPXCHG, {gpr(8, 1), ah});
    c.add(ZYDIS_MNEMONIC_CMPXCHG, {data(1), dh}, lock);
    c.add(ZYDIS_MNEMONIC_OR, {mem(4, ZYDIS_REGISTER_RSP, 0x20), imm(0)}, lock);        // a fence, as compilers write it

    for (const unsigned bits : {16u, 32u, 64u})
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BTS, ZYDIS_MNEMONIC_BTR, ZYDIS_MNEMONIC_BTC}) {
            c.add(m, {data(bits / 8), gpr(bits, 12)}, lock);
            c.add(m, {data(bits / 8, 0x45), gpr(bits, 12)}, lock);
            c.add(m, {data(bits / 8), imm(5)}, lock);
            c.add(m, {data(bits / 8), imm(bits - 1)}, lock);
            c.add(m, {data(bits / 8), imm(bits + 3)}, lock);                   // counts modulo the width
        }
    for (const CaseOptions& options : {CaseOptions{}, lock}) {
        c.add(ZYDIS_MNEMONIC_CMPXCHG8B, {data(8)}, options);
        c.add(ZYDIS_MNEMONIC_CMPXCHG8B, {data(8, 0x45)}, options);
        c.add(ZYDIS_MNEMONIC_CMPXCHG16B, {data(16)}, options);
        c.add(ZYDIS_MNEMONIC_CMPXCHG16B, {data(16, 0x50)}, options);
    }
}

}  // namespace nue::x64test
