// Delay slots, and the load delay of the R3000A: the register that a load writes still has its old value for the one instruction that runs next (cpu_mips.md 4.2; ares ps1/cpu/delay-slots.cpp is the reference).
// The rules, worked out while the code is written:
//   - the next instruction does not name the register, which is nearly every load of compiled code: a load is an assignment;
//   - it reads the register: the old value is put in `late_` before the load, and that instruction reads `late_` (Unit::read32);
//   - it is `lwl` or `lwr` of the same register: they take the value that is on its way, so nothing is late for them;
//   - it is another load of the same register: the first one is lost, and the instruction after both still sees what was there before them;
//   - the load is in a delay slot: "next" is the first instruction at the target. When it reads the register, control goes to a copy of it that reads `late_` (late_label), and from there back to the function;
//   - the target is not known, or in another function that does read it: the value arrives one instruction early. Those loads are listed in the analysis output (early_loads).
#include "emit/flow_writer.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::mips::recomp {

void FunctionWriter::slot(uint32_t at, uint32_t next, const char* where) {
    const Instruction* s = slot_of(at);
    if (!s) return;
    unit_->set_next(next);
    if (where) unit_->set_next_text(where);
    else if (checked_ && may_leave(*s)) want(next);
    one(*s);
}

bool FunctionWriter::may_leave(const Instruction& i) {
    if (!i.valid || i.descriptor->isTrap) return true;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_syscall: case RABBITIZER_INSTR_ID_cpu_break:
    case RABBITIZER_INSTR_ID_cpu_add: case RABBITIZER_INSTR_ID_cpu_addi: case RABBITIZER_INSTR_ID_cpu_sub:
    case RABBITIZER_INSTR_ID_cpu_dadd: case RABBITIZER_INSTR_ID_cpu_daddi: case RABBITIZER_INSTR_ID_cpu_dsub: return true;
    default: return i.op() == 0x10 && i.rs() >= 16;                      // rfe, eret, ei, di, tlb*
    }
}

bool FunctionWriter::leaves_alone(const Instruction& i, unsigned reg) {
    if (may_leave(i) || i.id >= RABBITIZER_INSTR_ID_cpu_MAX) return false;
    const unsigned op = i.op();
    const bool followed = (op == 0 && i.function() < 0x30) || (op >= 0x09 && op <= 0x0F) || (op >= 0x20 && op <= 0x2E) || op == 0x37 || op == 0x3F;
    return followed && !(i.writes() >> reg & 1);
}

unsigned FunctionWriter::loaded_by(const Instruction& i) {
    if (!i.valid || !i.loads_late()) return 0;
    const uint32_t written = i.writes();
    for (unsigned n = 1; n < 32; ++n) if (written >> n & 1) return n;
    return 0;
}

// `i` runs right after a load of `reg`. 1: it reads the old value. 0: it does not, and the load is over after it. -1: it loads the same register, so the question goes to the next one.
static int reads_old_value(const Instruction& i, unsigned reg) {
    if (!i.valid) return 0;
    const bool merges = i.op() == 0x22 || i.op() == 0x26;                // lwl, lwr: rt is the value on its way
    const uint32_t reads = merges ? 1u << i.rs() : i.reads();
    if (reads >> reg & 1) return 1;
    return i.loads_late() && (i.writes() >> reg & 1) ? -1 : 0;
}

bool FunctionWriter::reads_old(uint32_t at, unsigned reg) const {
    for (; inside(at); at += 4) if (const int answer = reads_old_value(code(at), reg); answer >= 0) return answer;
    return false;
}

void FunctionWriter::early(uint32_t load, uint32_t target, const Instruction* i, unsigned reg) {
    const Layout::Target t = layout_.target(index_, target, i);
    if (t.kind == Layout::Target::Kind::import) return;                  // the host's functions run when the load is done
    if (t.kind == Layout::Target::Kind::function) {
        const GuestFunction& f = layout_.analysis.functions[t.index];
        const ProgramSection& s = layout_.program.sections[f.section];
        int answer = -1;
        for (uint32_t at = f.address; answer < 0 && at - f.address < f.size; at += 4) {
            const uint32_t offset = at - s.address;
            if (offset + 4 > s.bytes.size()) break;
            answer = reads_old_value(decode(layout_.program.profile, at, load_guest<uint32_t, false>(s.bytes.data() + offset)), reg);          // the processors with a load delay are little-endian
        }
        if (answer != 1) return;
    }
    early_.push_back(load);
}

void FunctionWriter::keep_old(unsigned reg) { unit_->line("const uint32_t old_ = lo32(ctx.r[%u]);", reg); }

std::string FunctionWriter::late_label(uint32_t at, unsigned reg) {
    const std::pair<uint32_t, unsigned> copy(at, reg);
    if (std::find(copies_.begin(), copies_.end(), copy) == copies_.end()) copies_.push_back(copy);
    char text[32];
    std::snprintf(text, sizeof text, "late_%08X_%u", at, reg);
    return text;
}

void FunctionWriter::go_on(const Flow& f) {
    if (f.late) {
        unit_->line("goto %s;", late_label(f.next, f.late).c_str());
        return;
    }
    const uint32_t next = f.next < end_ ? f.next : end_;
    want(next);                                                          // reached from above or not: that does not change with the copy
    unit_->line("goto loc_%08X;", next);
}

}  // namespace nue::legacy::mips::recomp
