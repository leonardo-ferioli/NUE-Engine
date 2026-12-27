// The family of shifts and bits (src/legacy/x64/recomp/emit_bits.cpp).
//
// What the manual leaves undefined depends on the count, which the decoder does not look at: it calls OF undefined for every shift. So the cases with an
// immediate say it themselves. Bit offsets that leave the operand reach the harness's memory only with 16 bits; the rest of them is in test_bits.cpp.
#include "cases.hpp"

namespace nue::x64test {
namespace {

constexpr uint32_t kCarry = 1u << 0, kParityFlag = 1u << 2, kAdjust = 1u << 4, kSignFlag = 1u << 7, kOverflowFlag = 1u << 11;

const Operand cl = reg(ZYDIS_REGISTER_CL), ah = reg(ZYDIS_REGISTER_AH), ch = reg(ZYDIS_REGISTER_CH), dh = reg(ZYDIS_REGISTER_DH), bh = reg(ZYDIS_REGISTER_BH);

unsigned masked(unsigned bits, unsigned count) { return count & (bits == 64 ? 63 : 31); }

// 0 after masking: no flag may change. 1: OF is defined, and a rotate has nothing undefined left.
CaseOptions by_count(bool rotate, unsigned bits, unsigned count) {
    CaseOptions o;
    if (masked(bits, count) == 0) o.ignored_flags = 0;
    if (masked(bits, count) == 1) o.ignored_flags = rotate ? 0 : kAdjust;
    return o;
}
CaseOptions ignoring(uint32_t flags) { CaseOptions o; o.ignored_flags = flags; return o; }

void shifts(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_SHL, ZYDIS_MNEMONIC_SHR, ZYDIS_MNEMONIC_SAR, ZYDIS_MNEMONIC_ROL, ZYDIS_MNEMONIC_ROR, ZYDIS_MNEMONIC_RCL,
                                  ZYDIS_MNEMONIC_RCR}) {
        const bool rotate = m == ZYDIS_MNEMONIC_ROL || m == ZYDIS_MNEMONIC_ROR || m == ZYDIS_MNEMONIC_RCL || m == ZYDIS_MNEMONIC_RCR;
        const auto immediate = [&](const Operand& o, unsigned bits, unsigned count) { c.add(m, {o, imm(count)}, by_count(rotate, bits, count)); };
        for (const unsigned bits : {8u, 16u, 32u, 64u}) {
            for (const unsigned count : {0u, 1u, 3u, bits - 1, bits, bits + 1, bits + 2, 24u, 31u, 32u, 33u, 64u, 255u}) immediate(gpr(bits, 0), bits, count);
            immediate(gpr(bits, 9), bits, 5);
            immediate(data(bits / 8), bits, 1);
            immediate(data(bits / 8), bits, 7);
            immediate(data_indexed(bits / 8, 4), bits, 0);
            immediate(data_indexed(bits / 8, 4), bits, 2);
            c.add(m, {gpr(bits, 0), cl});
            c.add(m, {gpr(bits, 13), cl});
            c.add(m, {data(bits / 8), cl});
            c.add(m, {data_indexed(bits / 8, 8), cl});
        }
        immediate(ah, 8, 1);
        immediate(bh, 8, 6);
        immediate(gpr(8, 6), 8, 3);                    // sil, which has the number of dh
        c.add(m, {dh, cl});
        c.add(m, {ch, cl});                            // the count and its neighbour
        c.add(m, {gpr(64, 1), cl});                    // the count is part of what moves
    }
    // The long form with a count of 1, which an assembler does not choose, and the second number of shl.
    c.bytes({0xC1, 0xE0, 0x01}, by_count(false, 32, 1));           // shl eax, 1
    c.bytes({0x66, 0xC1, 0xE8, 0x01}, by_count(false, 16, 1));     // shr ax, 1
    c.bytes({0xC0, 0xC2, 0x01}, by_count(true, 8, 1));             // rol dl, 1
    c.bytes({0x48, 0xC1, 0xDA, 0x01}, by_count(true, 64, 1));      // rcr rdx, 1
    c.bytes({0xC1, 0xF0, 0x03}, by_count(false, 32, 3));           // shl eax, 3
    c.bytes({0xD1, 0xF2}, by_count(false, 32, 1));                 // shl edx, 1
    c.bytes({0x48, 0xD3, 0xF2});                                   // shl rdx, cl
}

void double_shifts(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_SHLD, ZYDIS_MNEMONIC_SHRD}) {
        for (const unsigned bits : {16u, 32u, 64u}) {
            // 16-bit operands and a count above 16: the result is undefined, and yet all processors give the same one, but for CF.
            const CaseOptions wide = ignoring(kCarry | kOverflowFlag | kAdjust), any = bits == 16 ? wide : CaseOptions{};
            const auto options = [&](unsigned count) { return bits == 16 && masked(bits, count) > 16 ? wide : by_count(false, bits, count); };
            for (const unsigned count : {0u, 1u, 5u, bits - 1, bits, bits + 1, 31u, 65u}) c.add(m, {gpr(bits, 0), gpr(bits, 2), imm(count)}, options(count));
            c.add(m, {gpr(bits, 9), gpr(bits, 14), imm(1)}, options(1));
            c.add(m, {gpr(bits, 2), gpr(bits, 2), imm(7)}, options(7));      // a rotate
            c.add(m, {data(bits / 8), gpr(bits, 10), imm(1)}, options(1));
            c.add(m, {data(bits / 8), gpr(bits, 10), imm(9)}, options(9));
            c.add(m, {gpr(bits, 0), gpr(bits, 2), cl}, any);
            c.add(m, {gpr(bits, 9), gpr(bits, 14), cl}, any);
            c.add(m, {data(bits / 8), gpr(bits, 2), cl}, any);
            c.add(m, {data_indexed(bits / 8, 4), gpr(bits, 11), cl}, any);
            c.add(m, {gpr(bits, 0), gpr(bits, 1), cl}, any);                 // the count is part of what comes in
        }
    }
}

void bit_tests(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BT, ZYDIS_MNEMONIC_BTS, ZYDIS_MNEMONIC_BTR, ZYDIS_MNEMONIC_BTC}) {
        for (const unsigned bits : {16u, 32u, 64u}) {
            c.add(m, {gpr(bits, 0), gpr(bits, 1)});
            c.add(m, {gpr(bits, 9), gpr(bits, 14)});
            c.add(m, {gpr(bits, 2), gpr(bits, 2)});
            for (const unsigned offset : {0u, 5u, bits - 1, bits, bits + 3, 255u}) {
                c.add(m, {gpr(bits, 0), imm(offset)});
                c.add(m, {data(bits / 8), imm(offset)});                     // stays in the operand
            }
            c.add(m, {gpr(bits, 11), imm(7)});
            c.add(m, {data_indexed(bits / 8, 8), imm(1)});
            c.add(m, {data(bits / 8), gpr(bits, 12)});                       // r12 is 0 to 7
            c.add(m, {data_indexed(bits / 8, 2), gpr(bits, 12)});
        }
        // Any offset of 16 bits: 4096 bytes back to 4095 on, from the middle of the 8192 that are there.
        c.add(m, {data(2, 0xC00), gpr(16, 0)});
        c.add(m, {data(2, 0xC00), gpr(16, 10)});
    }
}

void scans_and_counts(Cases& c) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BSF, ZYDIS_MNEMONIC_BSR, ZYDIS_MNEMONIC_POPCNT, ZYDIS_MNEMONIC_LZCNT, ZYDIS_MNEMONIC_TZCNT}) {
        for (const unsigned bits : {16u, 32u, 64u}) {
            c.add(m, {gpr(bits, 0), gpr(bits, 1)});
            c.add(m, {gpr(bits, 9), gpr(bits, 14)});
            c.add(m, {gpr(bits, 2), gpr(bits, 2)});
            c.add(m, {gpr(bits, 0), gpr(bits, 12)});                         // often 0
            c.add(m, {gpr(bits, 2), data(bits / 8)});
            c.add(m, {gpr(bits, 8), data_indexed(bits / 8, 8)});
        }
    }
}

void bmi1(Cases& c) {
    for (const unsigned bits : {32u, 64u}) {
        c.add(ZYDIS_MNEMONIC_ANDN, {gpr(bits, 0), gpr(bits, 1), gpr(bits, 2)});
        c.add(ZYDIS_MNEMONIC_ANDN, {gpr(bits, 9), gpr(bits, 14), gpr(bits, 9)});
        c.add(ZYDIS_MNEMONIC_ANDN, {gpr(bits, 2), gpr(bits, 10), data(bits / 8)});
        // CF and OF are cleared; the decoder calls them undefined.
        const CaseOptions extract = ignoring(kAdjust | kSignFlag | kParityFlag);
        c.add(ZYDIS_MNEMONIC_BEXTR, {gpr(bits, 0), gpr(bits, 1), gpr(bits, 2)}, extract);
        c.add(ZYDIS_MNEMONIC_BEXTR, {gpr(bits, 8), data(bits / 8), gpr(bits, 10)}, extract);
        c.add(ZYDIS_MNEMONIC_BEXTR, {gpr(bits, 1), gpr(bits, 9), gpr(bits, 12)}, extract);      // no bits: the result is 0
        for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BLSI, ZYDIS_MNEMONIC_BLSMSK, ZYDIS_MNEMONIC_BLSR}) {
            c.add(m, {gpr(bits, 0), gpr(bits, 1)});
            c.add(m, {gpr(bits, 9), gpr(bits, 9)});
            c.add(m, {gpr(bits, 2), gpr(bits, 12)});
            c.add(m, {gpr(bits, 11), data(bits / 8)});
        }
    }
}

void crc32(Cases& c) {
    for (const unsigned bits : {32u, 64u}) {
        c.add(ZYDIS_MNEMONIC_CRC32, {gpr(bits, 0), gpr(8, 2)});
        c.add(ZYDIS_MNEMONIC_CRC32, {gpr(bits, 9), data(1)});
        c.add(ZYDIS_MNEMONIC_CRC32, {gpr(bits, 0), gpr(bits, 1)});
        c.add(ZYDIS_MNEMONIC_CRC32, {gpr(bits, 10), gpr(bits, 10)});
        c.add(ZYDIS_MNEMONIC_CRC32, {gpr(bits, 2), data(bits / 8)});
    }
    c.add(ZYDIS_MNEMONIC_CRC32, {gpr(32, 2), ah});
    c.add(ZYDIS_MNEMONIC_CRC32, {gpr(32, 0), gpr(16, 1)});
    c.add(ZYDIS_MNEMONIC_CRC32, {gpr(32, 8), data(2)});
}

}  // namespace

void add_cases(Cases& c) {
    shifts(c);
    double_shifts(c);
    bit_tests(c);
    scans_and_counts(c);
    bmi1(c);
    crc32(c);
}

}  // namespace nue::x64test
