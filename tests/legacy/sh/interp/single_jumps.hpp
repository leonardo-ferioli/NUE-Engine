// Every jump, call and return, each with every kind of instruction in its slot that could see what the jump did, or change what the jump goes by; `trapa`, `sleep` and `pref` alone. The maker of the guest writes them, and the
// test finds them again: both go through this list. 64 bytes each:
//
//   +00  mov.l =target,r1         jumps through a register that the tool can follow. `asks`: a nop, and the test puts the target in r1
//   +02  sts pr,r14
//   +04  the jump
//   +06  its slot                 a nop, when it has none
//   +08  add #1,r0 ; lds r14,pr ; rts ; nop          a call comes back here, and a jump that is not taken goes on
//   +18  add #2,r0 ; rts ; nop                       the target
//   +20  data
#pragma once

#include "pipeline_cases.hpp"

namespace nue::legacy::sh::test {

struct SlotWord { Op op = Op::nop; uint8_t n = 0, m = 0, raw = 0; };
struct JumpCase {
    Op op = Op::invalid;
    SlotWord slot;
    bool asks = false;
    uint32_t address = 0;
};
inline constexpr uint32_t kJumpBytes = 64, kJumpTarget = 0x18, kJumpAt = 4;

inline bool through_register(Op op) { return op == Op::braf || op == Op::bsrf || op == Op::jmp || op == Op::jsr; }
inline bool from_program_counter(Op op) { return op == Op::braf || op == Op::bsrf; }
// What the register of a jump holds.
inline uint32_t register_of(const JumpCase& c) { return from_program_counter(c.op) ? kJumpTarget - (kJumpAt + 4) : c.address + kJumpTarget; }

// r4 and r6 point to memory or to a device, r7 to a store queue now and then, r15 to a stack.
inline std::vector<SlotWord> slot_words(Profile p) {
    std::vector<SlotWord> out = {
        {},
        {Op::clrt}, {Op::sett}, {Op::movt, r3}, {Op::tst, r1, r1}, {Op::dt, r1}, {Op::addc, r3, r5},                                           // T, before and after
        {Op::mov_imm, r1, 0, 0}, {Op::add_imm, r1, 0, 4}, {Op::mov_l_load_inc, r1, r4}, {Op::mov_l_load, r1, r15},                              // the register of the jump
        {Op::sts_pr, r3}, {Op::sts_l_pr, r15}, {Op::lds_pr, 0, r5}, {Op::lds_l_pr, 0, r15},                                                     // PR
        {Op::stc_sr, r3}, {Op::ldc_sr, 0, r5}, {Op::ldc_l_sr, 0, r15}, {Op::add_imm, r15, 0, 0xF8},                                             // what `rte` took
        {Op::mac_l, r4, r6}, {Op::mac_w, r4, r4}, {Op::div1, r3, r5}, {Op::mov_l_store_dec, r4, r5}, {Op::sleep},
    };
    if (p == Profile::sh2) {                                     // counted from where the jump goes. The distances lead into the data, from the target as from the place behind the slot
        for (const SlotWord& w : {SlotWord{Op::mova, 0, 0, 6}, SlotWord{Op::mov_l_pc, r3, 0, 6}, SlotWord{Op::mov_w_pc, r3, 0, 13}}) out.push_back(w);
    } else {
        for (const SlotWord& w : {SlotWord{Op::pref, r7}, SlotWord{Op::ldc_spc, 0, r5}, SlotWord{Op::ldc_ssr, 0, r5}, SlotWord{Op::stc_bank, r3, 1}, SlotWord{Op::ocbwb, r4}, SlotWord{Op::lds_fpscr, 0, r5},
                                  SlotWord{Op::fschg}, SlotWord{Op::frchg}, SlotWord{Op::fadd, 2, 5}, SlotWord{Op::fcmp_gt, 2, 5}, SlotWord{Op::fmov_load_inc, 3, r4}}) out.push_back(w);
    }
    return out;
}

inline std::vector<JumpCase> all_jumps(Profile p, uint32_t begin) {
    std::vector<JumpCase> out;
    const auto add = [&](Op op, const SlotWord& slot, bool asks) { out.push_back({op, slot, asks, begin + uint32_t(out.size()) * kJumpBytes}); };
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const Op op = Op(o);
        const isa::Row& row = isa::row(op);
        if (row.level > (p == Profile::sh4 ? 4 : 2)) continue;
        if (!(row.flags & isa::kBranch) && op != Op::trapa && op != Op::sleep && op != Op::pref) continue;
        if (!(row.flags & isa::kDelayed)) { add(op, {}, false); continue; }
        for (const SlotWord& slot : slot_words(p)) for (const bool asks : {false, true}) if (!asks || through_register(op)) add(op, slot, asks);
    }
    return out;
}

inline void put_jump(Assembler& a, const JumpCase& c) {
    const auto to = [&](uint32_t offset) { while (a.here() - c.address < offset) a.nop(); };
    if (through_register(c.op) && !c.asks) a.op(Op::mov_l_pc, r1, 0, 7); else a.nop();
    a.op(Op::sts_pr, r14);
    switch (c.op) {
        case Op::trapa: a.op(c.op, 0, 0, 33); break;
        case Op::pref: a.op(c.op, r7); break;
        case Op::sleep: case Op::rts: case Op::rte: a.op(c.op); break;
        default: if (through_register(c.op)) a.op(c.op, 0, r1); else a.op(c.op, 0, 0, (kJumpTarget - kJumpAt - 4) / 2); break;
    }
    a.op(c.slot.op, c.slot.n, c.slot.m, c.slot.raw);
    a.add(1, r0); a.op(Op::lds_pr, 0, r14); a.rts(); a.nop();
    to(kJumpTarget);
    a.add(2, r0); a.rts(); a.nop();
    to(0x20);
    a.word(register_of(c));
    while (a.here() - c.address < kJumpBytes) a.word(literal_of_case(a.here() * 4));
}

inline Program jumps_program(Profile p, uint32_t begin, const std::string& name) {
    Assembler a(begin, p);
    std::vector<ProgramFunction> functions;
    for (const JumpCase& c : all_jumps(p, begin)) {
        // Where nobody can say where a jump goes, its target is a function that the project named.
        functions.push_back({"", 0, c.address, c.asks ? kJumpTarget : 0x20});
        if (c.asks) functions.push_back({"", 0, c.address + kJumpTarget, 6});
        put_jump(a, c);
    }
    Program out = a.program(name);
    out.functions = functions;
    out.entry = begin;
    return out;
}

}  // namespace nue::legacy::sh::test
