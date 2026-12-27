// Guest time in generated code. The cost of a straight piece of code is added to ctx.cycles where it ends: on every way out of it, so that whatever way the program takes, it has paid for the instructions it ran and for
// nothing else. The host is asked whether something is due (SH_CHECKPOINT) before a jump backwards and where a function begins that calls, loops or goes on elsewhere: every way that comes back to the same place passes
// one of the two.
#include "emit/flow_cost.hpp"
#include "emit/flow_function.hpp"

namespace nue::legacy::sh::recomp {

void FunctionWriter::charge(const Instruction& i) {
    pending_ += cost_of(i.op);
    if (i.is(isa::kDelayed)) pending_ += cost_of(at(i.address + 2).op);
}

void FunctionWriter::spend(Lines& lines) const {
    if (config_.checkpoints && pending_) lines.push_back("ctx.cycles += " + std::to_string(pending_) + "u;");
}

Lines FunctionWriter::back(uint32_t from, uint32_t to) const {
    const std::string what = "(" + hex(to) + ", " + std::to_string(pending_) + ")";
    if (function_.idle.count(from)) return {"SH_IDLE" + what};
    const auto looks = function_.idle_if.find(from);
    if (looks == function_.idle_if.end()) return {"SH_CHECKPOINT" + what};
    // The loop only looks at memory, if that is what its registers point to: a register of a device can change with time alone, and the program would sleep past it.
    std::string all;
    for (const GuestFunction::Look& l : looks->second) {
        const std::string base = l.reg < 16 ? "ctx.r[" + std::to_string(l.reg) + "]" : "ctx.gbr";
        all += (all.empty() ? "" : " && ") + ("SH_MEMORY::direct(" + base + (l.offset ? " + " + std::to_string(l.offset) + "u" : "") + ")");
    }
    return {"if (" + (all.empty() ? std::string("true") : all) + ") { SH_IDLE" + what + " } else { SH_CHECKPOINT" + what + " }"};
}

// Behind these the program can be somewhere else, or stop: the host has the address of what comes next, and the time up to here.
Lines FunctionWriter::stops_after(const Instruction& i) {
    Lines out;
    const std::string next = hex(i.address + 2);
    switch (i.op) {
        case Op::trapa:
            spend(out);
            out.push_back("SH_TRAPA(" + hex(i.address) + ", " + std::to_string(i.uimm()) + "u, " + next + ")");
            break;
        case Op::sleep:
            spend(out);
            out.push_back("SH_SLEEP(" + next + ")");
            break;
        case Op::pref:
            if (!config_.checkpoints) { out.push_back("SH_PREF_SLOT(ctx.r[" + std::to_string(i.n) + "])"); return out; }
            spend(out);
            out.push_back("SH_PREF(ctx.r[" + std::to_string(i.n) + "], " + next + ")");
            break;
        default:                                                 // a write of SR
            out = translated(i);
            spend(out);
            out.push_back("SH_SR_WRITTEN(" + next + ")");
            break;
    }
    pending_ = 0;
    return out;
}

}  // namespace nue::legacy::sh::recomp
