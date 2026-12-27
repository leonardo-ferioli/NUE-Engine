#include "a32/passes/flow.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

// A target that the instruction itself says, when it writes pc from a value. kUnknown: it depends on a register or on memory that can change.
uint32_t constant_target(const Instr& i, const Image& image) {
    const Program& program = image.program();
    if (i.op == Op::Bx && i.rm == 15) return i.pc_read() & ~3u;                                     // bx pc, from Thumb to the ARM code behind it
    if (i.op == Op::Ldr && i.target != kUnknown && !(i.target & 3) && image.constant(i.target, 4)) {
        if (program.relocatable || !program.imports.empty()) return kUnknown;                       // the word in the file may not be the one in memory
        const uint32_t to = image.read(i.target, 4);
        if (program.isa == Isa::V4T) return i.thumb ? to | 1 : to & ~3u;
        return to & 1 ? to : to & ~3u;
    }
    if (i.data() && !i.s && !i.thumb) {
        if (i.target != kUnknown) return i.target & ~3u;                                            // add pc, pc, #n
        if (i.op == Op::Mov && i.has_imm && !program.relocatable) return i.imm & ~3u;
    }
    return kUnknown;
}

}  // namespace

Transfer transfer(const CodeFunction& function, const Instr& i, const Image& image) {
    Transfer t;
    const uint32_t next = i.end() | uint32_t(i.thumb);
    const auto found = function.sites.find(i.pc);
    const Site* const site = found == function.sites.end() ? nullptr : &found->second;
    switch (i.op) {
        case Op::Undefined: case Op::Bkpt: t.kind = Transfer::Stop; return t;
        case Op::Rfe: t.kind = Transfer::ExceptionReturn; return t;
        case Op::B:
            t.kind = site && site->way == Way::Call ? Transfer::Call : Transfer::Jump;              // mov lr, pc; b f
            t.target = i.target;
            t.certain = true;
            t.back = site && site->back ? site->back : next;
            return t;
        case Op::Bl: case Op::Blx: case Op::BlSecond: case Op::BlxSecond:
            t.links = site && site->way == Way::Jump;
            t.kind = t.links ? Transfer::Jump : Transfer::Call;
            t.certain = i.target != kUnknown;
            t.target = t.certain ? i.target : site ? site->target : kUnknown;
            t.back = next;
            if (site && site->way == Way::Switch && !site->targets.empty()) t.targets = &site->targets;
            return t;
        default: break;
    }
    if (!i.writes_pc()) return t;
    if ((i.data() && i.s) || (i.op == Op::Ldm && i.user)) { t.kind = Transfer::ExceptionReturn; return t; }
    t.kind = Transfer::Jump;
    t.target = constant_target(i, image);
    t.certain = t.target != kUnknown;
    if (!site) return t;
    switch (site->way) {
        case Way::Return: t.kind = Transfer::Return; break;
        case Way::Call: t.kind = Transfer::Call; break;
        case Way::Jump: break;
        case Way::Switch: if (!site->targets.empty()) { t.kind = Transfer::Switch; t.targets = &site->targets; } break;
        case Way::ExceptionReturn: t.kind = Transfer::ExceptionReturn; break;
    }
    if (!t.certain) t.target = site->target;
    t.back = site->back ? site->back : next;
    return t;
}

bool falls(const Instr& i, const Transfer& t) {
    if (i.cond != kAlways) return true;
    return t.kind == Transfer::None || (t.kind == Transfer::Call && !t.targets && (t.back & ~1u) == i.end());
}

Reach reach(const CodeFunction& function, const Analysis& analysis, uint32_t key) {
    if (const auto it = function.code.find(key & ~1u); it != function.code.end() && it->second.thumb == bool(key & 1)) return Reach::Here;
    return analysis.find(key) ? Reach::Function : Reach::Elsewhere;
}

uint32_t condition_flags(uint32_t cond) {
    static constexpr uint8_t kReads[] = {kZ, kZ, kC, kC, kN, kN, kV, kV, kC | kZ, kC | kZ, kN | kV, kN | kV, kZ | kN | kV, kZ | kN | kV, 0, 0};
    return kReads[cond & 15];
}
uint32_t flags_read(const Instr& i) {
    switch (i.op) {
        case Op::Adc: case Op::Sbc: case Op::Rsc: return kC;
        case Op::Mrs: return i.saved ? 0 : kNZCV;
        case Op::Svc: return kNZCV;                                 // what the console does with them is not known here
        default: return i.shift == Shift::Rrx ? kC : 0;             // also the offset of a load
    }
}
uint32_t flags_written(const Instr& i) {
    if (i.data()) {
        if ((!i.s && !i.compares()) || i.rd == 15) return 0;         // into pc: the saved status register comes back, which the run time does
        if (!i.logical()) return kNZCV;
        return kN | kZ | (i.has_imm ? (i.rotated ? kC : 0) : i.shift != Shift::None ? kC : 0);
    }
    switch (i.op) {
        case Op::Mul: case Op::Mla: case Op::Umull: case Op::Umlal: case Op::Smull: case Op::Smlal: return i.s ? kN | kZ : 0;
        case Op::Msr: return !i.saved && (i.fields & 8) ? kNZCV : 0;
        case Op::Mrc: case Op::Vmrs: return i.s && i.rd == 15 ? kNZCV : 0;
        default: return 0;
    }
}
uint32_t flags_replaced(const Instr& i) {
    const uint32_t written = flags_written(i);
    return i.data() && i.logical() && i.rs >= 0 ? written & ~kC : written;         // an amount of 0 leaves C
}

}  // namespace nue::legacy::arm::tool::a32
