// The instructions of the comparison, for the program that writes the guest and for the one that runs it: every one of Ext::Base and Ext::Paired in every form with
// `o`, `.`, `l` and `a`, each with a few operands taken at random. A function is the instruction and what shows where it went:
//
//   word; addi r3, r3, 1; blr
//
// Branches go over the addi, or to `landing` (addi r4, r4, 1; blr). The code lies low, where a conditional branch reaches with an absolute address too.
#pragma once
#include "conformance/gekko/state.hpp"
#include "isa/isa.hpp"

#include <string_view>
#include <vector>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kLanding = 0x3100, kWordCode = 0x3110;
inline uint32_t word_function(size_t n) { return kWordCode + uint32_t(n) * 16; }

// Why an instruction is not compared, or null.
inline const char* not_compared(tool::Op op, uint32_t modifiers) {
    using tool::Op;
    switch (op) {
        case Op::divw: case Op::divwu: case Op::mullw: return modifiers & tool::kOe ? "pureikyubu stops at the forms with o" : nullptr;
        case Op::mfsr: case Op::mfsrin: case Op::mtsr: case Op::mtsrin: case Op::tlbie: case Op::tlbsync: return "the recompiled code stops: guest addresses are translated by no table";
        case Op::eciwx: case Op::ecowx: return "both stop: no console has a device on that port";
        case Op::rfi: return "the bridge does it, in a hook";
        case Op::icbi: return modifiers ? "no processor has a form with a dot, only the table" : nullptr;
        default: return nullptr;
    }
}

inline bool is_branch(tool::Op op) { return op == tool::Op::b || op == tool::Op::bc || op == tool::Op::bclr || op == tool::Op::bcctr; }
// Reaches memory. The hints and flushes of the caches do not: neither side has any.
inline bool is_memory(tool::Op op) {
    using tool::Op;
    switch (op) {
        case Op::lbz: case Op::lbzu: case Op::lbzx: case Op::lbzux: case Op::lhz: case Op::lhzu: case Op::lhzx: case Op::lhzux: case Op::lha: case Op::lhau: case Op::lhax: case Op::lhaux:
        case Op::lwz: case Op::lwzu: case Op::lwzx: case Op::lwzux: case Op::lhbrx: case Op::lwbrx: case Op::lwarx: case Op::lmw: case Op::lswi: case Op::lswx:
        case Op::lfs: case Op::lfsu: case Op::lfsx: case Op::lfsux: case Op::lfd: case Op::lfdu: case Op::lfdx: case Op::lfdux:
        case Op::stb: case Op::stbu: case Op::stbx: case Op::stbux: case Op::sth: case Op::sthu: case Op::sthx: case Op::sthux: case Op::stw: case Op::stwu: case Op::stwx: case Op::stwux:
        case Op::sthbrx: case Op::stwbrx: case Op::stwcx_rc: case Op::stmw: case Op::stswi: case Op::stswx:
        case Op::stfs: case Op::stfsu: case Op::stfsx: case Op::stfsux: case Op::stfd: case Op::stfdu: case Op::stfdx: case Op::stfdux: case Op::stfiwx:
        case Op::psq_l: case Op::psq_lu: case Op::psq_lx: case Op::psq_lux: case Op::psq_st: case Op::psq_stu: case Op::psq_stx: case Op::psq_stux:
        case Op::dcbz: case Op::dcbz_l: return true;
        default: return false;
    }
}
inline bool is_quantized(tool::Op op) { return op >= tool::Op::psq_l && op <= tool::Op::psq_stx; }
inline bool with_update(tool::Op op) {
    const std::string_view name = tool::info(op).name;
    return is_memory(op) && (name.ends_with("u") || name.ends_with("ux"));
}
// Of a memory instruction: the displacement, or none and rB counts, or neither.
inline bool has_offset(tool::Op op) { return tool::info(op).operands[1] == tool::Field::offset || tool::info(op).operands[1] == tool::Field::ps_offset; }
inline bool has_index(tool::Op op) { return is_memory(op) && !has_offset(op) && op != tool::Op::lswi && op != tool::Op::stswi; }

class GekkoWords {
public:
    std::vector<uint32_t> words;

    GekkoWords() {
        using namespace tool;
        // Branches first: they have to lie low.
        for (int pass = 0; pass < 2; ++pass)
            for (size_t n = 1; n < size_t(Op::count); ++n) {
                const Op op = Op(n);
                const OpInfo& o = info(op);
                if ((o.ext != Ext::Base && o.ext != Ext::Paired) || is_branch(op) == (pass == 1)) continue;
                for (uint32_t m = 0; m < 16; ++m) {
                    if ((m & o.modifiers) != m || not_compared(op, m)) continue;
                    const int rounds = o.operands[0] == Field::none ? 1 : is_branch(op) ? 12 : op == Op::mfspr || op == Op::mtspr ? 24 : 5;
                    for (int round = 0; round < rounds; ++round) words.push_back(make(op, m, word_function(words.size())));
                }
            }
    }

private:
    uint32_t next() { state_ ^= state_ << 13; state_ ^= state_ >> 17; state_ ^= state_ << 5; return state_; }
    int32_t below(uint32_t n) { return int32_t((next() >> 8) % n); }
    template <size_t N> int32_t one_of(const int32_t (&list)[N]) { return list[below(uint32_t(N))]; }

    uint32_t make(tool::Op op, uint32_t modifiers, uint32_t at) {
        using namespace tool;
        const OpInfo& o = info(op);
        const bool memory = is_memory(op), update = with_update(op), several = op == Op::lmw || op == Op::lswi || op == Op::lswx;
        // Registers of an address: r5 to r9, and nothing or r0 in place of rA. What a load of several registers or one with update writes is another register, because the
        // other forms are invalid.
        const int32_t base = !memory ? below(32) : !update && below(4) == 0 ? 0 : 5 + below(5);
        int32_t index = !memory ? below(32) : 5 + below(5);
        if (memory && index == base) index = index == 9 ? 5 : index + 1;
        int32_t v[6] = {};
        for (int k = 0; k < 6 && o.operands[k] != Field::none; ++k) {
            switch (o.operands[k]) {
                case Field::rD: case Field::rS: v[k] = several ? 10 + below(op == Op::lmw ? 22 : 20) : memory ? (update ? one_of({0, 3, 4, 10, 17, 31}) : below(32)) : below(32); break;
                case Field::rA: v[k] = base; break;
                case Field::rB: v[k] = index; break;
                case Field::simm: v[k] = one_of({0, 1, -1, 2, 7, 0x7FFF, -0x8000, 0x1234, -300, int16_t(next())}); break;
                case Field::uimm: v[k] = one_of({0, 1, 0xFFFF, 0x8000, 0x7FFF, 0x1234, int32_t(next() & 0xFFFF)}); break;
                case Field::offset: v[k] = base == 0 ? int32_t(kWindow) + 0x80 + below(0x80) : one_of({0, 4, -8, 0x7FFF, -0x8000, int16_t(next())}); break;
                case Field::ps_offset: v[k] = base == 0 ? int32_t(kWindow) + 0x80 + below(0x80) : one_of({0, 8, -8, 2047, -2048, below(4096) - 2048}); break;
                case Field::NB: v[k] = below(32); break;
                case Field::L: case Field::sync_L: v[k] = 0; break;                 // with L the processor sees an invalid form
                case Field::spr: v[k] = spr(); break;
                case Field::tbr: v[k] = 268 + below(2); break;
                case Field::crm: case Field::mtfsf_FM: v[k] = one_of({0xFF, 0, 0x80, 1, below(256), below(256)}); break;
                case Field::mtfsf_IMM: v[k] = below(16); break;
                case Field::crfD: case Field::crfS: case Field::ps_I: case Field::ps_IX: v[k] = below(8); break;
                case Field::ps_W: case Field::ps_WX: v[k] = below(2); break;
                case Field::BO: v[k] = op == Op::bcctr ? one_of({4, 12, 20, 13, 5}) : one_of({0, 2, 4, 8, 10, 12, 16, 18, 20, 13, 5, 25, 27}); break;
                case Field::LI: case Field::BD: v[k] = int32_t((modifiers & kLk ? kLanding : at + 8) - (modifiers & kAa ? 0 : at)); break;
                default: v[k] = below(32); break;                                   // floating-point registers, bits, amounts, TO
            }
        }
        return encode(op, {v[0], v[1], v[2], v[3], v[4], v[5]}, modifiers);
    }
    int32_t spr() {
        const int32_t k = below(24);
        if (k < 3) return one_of({1, 8, 9});
        if (k < 5) return 26 + k - 3;
        if (k < 9) return 272 + k - 5;
        if (k < 18) return 912 + k - 9;                                             // the GQRs and HID2
        return one_of({1, 8, 9, 18, 19, 22, 1013});
    }
    uint32_t state_ = 0x2545F491;
};

}  // namespace nue::legacy::ppc::test
