// The compilers' routines that save and restore the registers of a caller, one instruction for each, called at the first register that is needed. Each label is a function
// that runs on into the next. They have no symbols of their own in most programs, and calls into their middle would make one flat function of them.
//
//   _savegpr_14   stw r14, -72(r11) ...  blr          750 family (CodeWarrior, GCC); _restgpr_14, _savefpr_14, _restfpr_14 in the same way
//   _restgpr_14_x lwz r14, -72(r11) ...  lwz r0, 4(r11); mtlr r0; mr r1, r11; blr
//   _savegpr0_14  std r14, -144(r1) ...  std r0, 16(r1); blr        64 bits; _savegpr1_14 over r12 without LR; _restgpr0_14, _savefpr_14, _restfpr_14
//   _restgpr0_29  ld r0, 16(r1); ld r29, -24(r1); mtlr r0; ...      in some versions the last ones take LR first, and r30 and r31 have a copy of their own
//   _savevr_20    li r12, -192; stvx v20, r12, r0 ...  blr          Cell; the 750 family has the words in its run time, and no such instructions
#include "analyse/explore.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr uint32_t kFirst = 14, kFirstVector = 20, kLongest = 48;

bool returns(const Insn& i) { return i.op == Op::bclr && ends(i); }
bool zero_from_memory(const Insn& i) { return (i.op == Op::lwz || i.op == Op::ld) && i.rd() == 0; }
// What stands between the last register and the return: LR into the frame or out of it, and the stack pointer.
bool closing(const Insn& i) {
    return zero_from_memory(i) || ((i.op == Op::stw || i.op == Op::std) && i.rd() == 0) || (i.op == Op::mtspr && i.spr() == 8) || (i.op == Op::or_ && i.ra() == 1) ||
           (i.op == Op::addi && i.rd() == 1);
}

// From the instruction at `at`, which is the one of register `reg`, to the return: the label of each register from there to r31. False: it is no such routine.
bool follow(const Code& code, uint32_t& at, const Insn& first, uint32_t reg, std::vector<uint32_t>& labels) {
    const int32_t bytes = first.op == Op::stw || first.op == Op::lwz ? 4 : 8;
    uint32_t link = 0;                                                          // an instruction that takes LR before the next register: the label is there
    for (uint32_t n = 0; n < kLongest; ++n, at += 4) {
        const Insn i = code.at(at);
        if (reg < 32 && i.op == first.op && i.rd() == reg && i.ra() == first.ra() && i.simm() == first.simm() + int32_t(reg - kFirst) * bytes) {
            labels[reg - kFirst] = link ? link : at;
            link = 0;
            ++reg;
        } else if (reg < 32 && zero_from_memory(i)) link = at;
        else if (returns(i)) { at += 4; return reg == 32; }
        else if (!closing(i)) return false;
    }
    return false;
}

void find_general(Explorer& e, uint32_t start) {
    const Insn first = e.code.at(start);
    std::vector<uint32_t> labels(32 - kFirst);
    uint32_t at = start;
    if (!follow(e.code, at, first, kFirst, labels)) return;
    // r30 and r31 again, behind the return.
    std::vector<uint32_t> again = labels;
    if (e.code.op(at) == first.op && e.code.at(at).rd() == 30 && follow(e.code, at, first, 30, again)) labels = again;
    for (const uint32_t label : labels) {
        e.add(label);
        if (first.op == Op::lwz || first.op == Op::ld) e.restores.insert(label);
    }
}

void find_vector(Explorer& e, uint32_t start) {
    const Op op = e.code.op(start + 4);
    uint32_t at = start;
    for (uint32_t reg = kFirstVector; reg < 32; ++reg, at += 8) {
        const Insn offset = e.code.at(at), access = e.code.at(at + 4);
        if (offset.op != Op::addi || offset.ra() != 0 || offset.simm() != -16 * int32_t(32 - reg) || access.op != op || access.rd() != reg || access.ra() != offset.rd()) return;
    }
    if (!returns(e.code.at(at))) return;
    for (uint32_t label = start; label < at; label += 8) e.add(label);
}
}  // namespace

void find_helpers(Explorer& e) {
    for (size_t n = 0; n < e.code.parts().size(); ++n) {
        const Code::Part& p = e.code.parts()[n];
        for (size_t k = 0; k < p.ops.size(); ++k) {
            const Op op = p.ops[k];
            const uint32_t at = p.begin + uint32_t(k * 4);
            if (op == Op::addi) {
                const Op next = e.code.op(at + 4);
                if ((next == Op::stvx || next == Op::lvx) && e.code.at(at + 4).rd() == kFirstVector && placed_like_a_start(e.code, at)) find_vector(e, at);
                continue;
            }
            if (op != Op::stw && op != Op::lwz && op != Op::std && op != Op::ld && op != Op::stfd && op != Op::lfd) continue;
            const Insn i = e.code.at(at);
            if (i.rd() == kFirst && i.ra() != 0 && placed_like_a_start(e.code, at)) find_general(e, at);
        }
    }
}

}  // namespace nue::legacy::ppc::tool::analysis
