// What the loads and stores do, written from the definitions of the PowerPC architecture, one byte at a time and with big-endian memory; the formats of the
// floating-point numbers are converted by their fields. It shares nothing with the recompiler but the decoder. The registers are those of integer/reference.hpp.
#pragma once
#include "integer/reference.hpp"

#include <vector>

namespace nue::legacy::ppc::test {

struct Machine {
    Registers g;
    uint64_t f[32][2] = {};                                             // the second half exists on the 750 family only
};
struct Access { uint32_t address, bytes; uint64_t value; bool store; };
inline bool operator==(const Access& a, const Access& b) { return a.address == b.address && a.bytes == b.bytes && a.value == b.value && a.store == b.store; }

// ---- lfs and stfs move a number from one format to the other without computing: a NaN keeps its bits, signalling ones too
inline uint64_t double_of_single(uint32_t w) {
    const uint64_t sign = uint64_t(w >> 31) << 63;
    const uint32_t exponent = w >> 23 & 0xFF;
    uint32_t fraction = w & 0x7FFFFF;
    if (exponent == 255) return sign | uint64_t(2047) << 52 | uint64_t(fraction) << 29;
    if (exponent != 0) return sign | uint64_t(exponent + 896) << 52 | uint64_t(fraction) << 29;
    if (fraction == 0) return sign;
    uint32_t e = 897;                                                   // a denormal single is an ordinary double
    while (!(fraction & 0x800000)) { fraction <<= 1; --e; }
    return sign | uint64_t(e) << 52 | uint64_t(fraction & 0x7FFFFF) << 29;
}
inline uint32_t single_of_double(uint64_t d) {                          // of a number that a single can hold
    const uint32_t exponent = uint32_t(d >> 52 & 2047);
    if (exponent > 896 || !(d << 1)) return uint32_t(d >> 32 & 0xC0000000u) | uint32_t(d >> 29 & 0x3FFFFFFFu);
    const uint64_t fraction = (d & ones(52)) | uint64_t(1) << 52;
    return uint32_t(d >> 32 & 0x80000000u) | uint32_t(fraction >> (29 + 897 - exponent));
}

class MemoryModel {
public:
    // `bytes` is guest memory from `first` on: whatever the instruction reaches has to be in there.
    MemoryModel(Machine& machine, bool wide, uint32_t block, uint32_t first, std::vector<uint8_t>& bytes) : m(machine), wide(wide), block(block), first(first), bytes(bytes) {}
    std::vector<Access> log;                                            // in the order in which they happen
    bool outside = false;

    // The address of the instruction, all 64 bits of it. Register 0 is a number for the forms without update, and a register for those with it.
    static uint64_t address(const Registers& g, const tool::Insn& i, bool wide) {
        const uint32_t opcode = i.word >> 26, a = i.bits(11, 16);
        const uint64_t left = a == 0 && !updates(i) ? 0 : g.r[a];
        uint64_t right;
        if (opcode != 31) right = extended(opcode == 58 || opcode == 62 ? i.word & 0xFFFC : i.word & 0xFFFF, 16);
        else if (i.op == tool::Op::lswi || i.op == tool::Op::stswi) right = 0;
        else right = g.r[i.bits(16, 21)];
        return (left + right) & (wide ? ~uint64_t(0) : 0xFFFFFFFFu);
    }
    static bool updates(const tool::Insn& i) {                          // by the encoding: one bit in the X forms, the odd opcodes, the lowest bits of the DS forms
        const uint32_t opcode = i.word >> 26;
        if (i.op == tool::Op::dcbz || i.op == tool::Op::dcbzl) return false;
        if (opcode == 31) return i.word >> 1 & 32;
        if (opcode == 58 || opcode == 62) return (i.word & 3) == 1;
        return (opcode & 1) && i.op != tool::Op::stmw;
    }

    // false: no load or store of this model.
    bool run(const tool::Insn& i) {
        using tool::Op;
        const uint32_t d = i.bits(6, 11), a = i.bits(11, 16);
        uint64_t* r = m.g.r;
        const uint64_t whole = address(m.g, i, wide);
        const uint32_t ea = uint32_t(whole);
        switch (i.op) {
            case Op::lbz: case Op::lbzu: case Op::lbzx: case Op::lbzux: r[d] = load(ea, 1); break;
            case Op::lhz: case Op::lhzu: case Op::lhzx: case Op::lhzux: r[d] = load(ea, 2); break;
            case Op::lwz: case Op::lwzu: case Op::lwzx: case Op::lwzux: r[d] = load(ea, 4); break;
            case Op::ld: case Op::ldu: case Op::ldx: case Op::ldux: r[d] = load(ea, 8); break;
            case Op::lha: case Op::lhau: case Op::lhax: case Op::lhaux: r[d] = extended(load(ea, 2), 16); break;
            case Op::lwa: case Op::lwax: case Op::lwaux: r[d] = extended(load(ea, 4), 32); break;
            case Op::lhbrx: r[d] = reversed(load(ea, 2), 2); break;
            case Op::lwbrx: r[d] = reversed(load(ea, 4), 4); break;
            case Op::ldbrx: r[d] = reversed(load(ea, 8), 8); break;
            case Op::lfs: case Op::lfsu: case Op::lfsx: case Op::lfsux:
                m.f[d][0] = double_of_single(uint32_t(load(ea, 4)));
                if (!wide) m.f[d][1] = m.f[d][0];
                break;
            case Op::lfd: case Op::lfdu: case Op::lfdx: case Op::lfdux: m.f[d][0] = load(ea, 8); break;

            case Op::stb: case Op::stbu: case Op::stbx: case Op::stbux: store(ea, 1, r[d]); break;
            case Op::sth: case Op::sthu: case Op::sthx: case Op::sthux: store(ea, 2, r[d]); break;
            case Op::stw: case Op::stwu: case Op::stwx: case Op::stwux: store(ea, 4, r[d]); break;
            case Op::std: case Op::stdu: case Op::stdx: case Op::stdux: store(ea, 8, r[d]); break;
            case Op::sthbrx: store(ea, 2, reversed(r[d], 2)); break;
            case Op::stwbrx: store(ea, 4, reversed(r[d], 4)); break;
            case Op::stdbrx: store(ea, 8, reversed(r[d], 8)); break;
            case Op::stfs: case Op::stfsu: case Op::stfsx: case Op::stfsux: store(ea, 4, single_of_double(m.f[d][0])); break;
            case Op::stfd: case Op::stfdu: case Op::stfdx: case Op::stfdux: store(ea, 8, m.f[d][0]); break;
            case Op::stfiwx: store(ea, 4, m.f[d][0]); break;

            case Op::lmw: for (uint32_t n = d; n < 32; ++n) r[n] = load(ea + 4 * (n - d), 4); break;
            case Op::stmw: for (uint32_t n = d; n < 32; ++n) store(ea + 4 * (n - d), 4, r[n]); break;
            case Op::lswi: string(d, ea, i.bits(16, 21) ? i.bits(16, 21) : 32, false); break;
            case Op::stswi: string(d, ea, i.bits(16, 21) ? i.bits(16, 21) : 32, true); break;
            case Op::lswx: string(d, ea, m.g.xer & 127, false); break;
            case Op::stswx: string(d, ea, m.g.xer & 127, true); break;
            case Op::dcbz: case Op::dcbzl: for (uint32_t k = 0; k < block; k += 8) store((ea & ~(block - 1)) + k, 8, 0); return true;
            default: return false;
        }
        if (updates(i)) r[a] = whole;                                   // after the load: of one register for both the address stays
        return true;
    }

private:
    Machine& m;
    bool wide;
    uint32_t block, first;
    std::vector<uint8_t>& bytes;

    static uint64_t reversed(uint64_t v, uint32_t n) { uint64_t out = 0; while (n-- > 0) { out = out << 8 | (v & 0xFF); v >>= 8; } return out; }
    uint64_t load(uint32_t at, uint32_t n) {
        uint64_t v = 0;
        for (uint32_t k = 0; k < n; ++k) { if (at + k - first >= bytes.size()) { outside = true; return 0; } v = v << 8 | bytes[at + k - first]; }
        log.push_back({at, n, v, false});
        return v;
    }
    void store(uint32_t at, uint32_t n, uint64_t v) {
        v &= ones(8 * n);
        for (uint32_t k = 0; k < n; ++k) { if (at + k - first >= bytes.size()) { outside = true; return; } bytes[at + k - first] = uint8_t(v >> 8 * (n - 1 - k)); }
        log.push_back({at, n, v, true});
    }
    // Byte after byte into the registers, from the high end of the low word; the rest of a register that gets one byte is 0. After r31 comes r0.
    void string(uint32_t reg, uint32_t at, uint32_t count, bool is_store) {
        uint64_t* r = m.g.r;
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t n = (reg + k / 4) & 31, shift = 24 - 8 * (k & 3);
            if (is_store) { store(at + k, 1, r[n] >> shift); continue; }
            if ((k & 3) == 0) r[n] = 0;
            r[n] |= load(at + k, 1) << shift;
        }
    }
};

}  // namespace nue::legacy::ppc::test
