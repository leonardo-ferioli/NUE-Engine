// Owner: package ppc-core. BO: 0x10 ignore the condition, 0x08 the value it must have, 0x04 leave CTR alone, 0x02 go when CTR has become 0.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

// The condition of a branch, "" when it is always taken. CTR is decremented in it.
std::string condition(Emitter& e) {
    const uint32_t bo = e.i.rd(), bi = e.i.ra();
    std::string c;
    if (!(bo & 4)) c = fmt::format("--{0}.u64, {0}.{1} {2} 0", e.ctr(), e.full_unsigned(), bo & 2 ? "==" : "!=");
    if (!(bo & 0x10)) {
        const std::string bit = fmt::format("{}{}", bo & 8 ? "" : "!", e.cr_bit(bi));
        c = c.empty() ? bit : fmt::format("(({}) & {}) != 0", c, bit);              // CTR changes whatever the bit says
    }
    return c;
}

// Goes to an address of the guest, out of this function or inside it, as the last statement of a branch.
void go(Emitter& e, uint32_t to) {
    if (to - e.fn.address < e.fn.size && !e.unit.external(to)) {
        if (e.options.poll_loops && to <= e.i.address) e.line("PPC_LOOP();");
        e.line("goto loc_{:X};", to);
    } else if (const Function* f = e.unit.function_at(to); f && !e.unit.external(to)) {
        e.line("PPC_TAIL_CALL_FUNC({});", f->name);
    } else if (e.unit.external(to)) {
        e.line("PPC_CALL_INDIRECT_FUNC(0x{:X});", to);
        e.line("return;");
    } else {
        e.problem("a branch to {:08X}, where no function starts", to);
        e.stop("UnresolvedBranch", e.i.address, fmt::format("to {:08X}", to));
    }
}

void call(Emitter& e, uint32_t to) {
    const uint32_t next = e.i.address + 4;
    e.line("ctx.lr = 0x{:X};", next);
    if (to == next) return;                                                         // bl .+4 reads the program counter
    if (e.unit.external(to)) e.line("PPC_CALL_INDIRECT_FUNC(0x{:X});", to);
    else if (const Function* f = e.unit.function_at(to)) e.line("PPC_CALL_FUNC({});", f->name);
    else { e.problem("a call to {:08X}, where no function starts", to); e.stop("UnresolvedBranch", e.i.address, fmt::format("to {:08X}", to)); }
}

void indirect(Emitter& e) {                                                         // the body of bclr and bcctr
    const bool to_ctr = e.i.op == Op::bcctr;
    if (e.i.link()) {
        e.line("{{ const uint32_t to = {};", to_ctr ? e.ctr() + ".u32" : "uint32_t(ctx.lr)");
        e.line("ctx.lr = 0x{:X};", e.i.address + 4);
        e.line("PPC_CALL_INDIRECT_FUNC(to & ~3u); }}");
    } else if (!to_ctr) {
        e.line("return;");
    } else if (const auto t = e.unit.jump_tables.find(e.i.address); t != e.unit.jump_tables.end()) {
        const JumpTable& table = t->second;
        e.line("switch ({}) {{", table.reg < 32 ? fmt::format("{}.u32", e.r(table.reg)) : e.ctr() + ".u32");
        for (size_t k = 0; k < table.labels.size(); ++k) e.line("case 0x{:X}: goto loc_{:X};", table.reg < 32 ? uint32_t(k) : table.labels[k], table.labels[k]);
        e.line("default: PPC_STOP(SwitchMiss, 0x{:X}, \"\");", e.i.address);
        e.line("}}");
    } else {
        e.line("PPC_CALL_INDIRECT_FUNC({}.u32 & ~3u);", e.ctr());
        e.line("return;");
    }
}
}  // namespace

bool emit_branch(Emitter& e) {
    switch (e.i.op) {
        case Op::b:
            e.i.link() ? call(e, e.unit.branch_target(e.i)) : go(e, e.unit.branch_target(e.i));
            return true;
        case Op::bc:
        case Op::bclr:
        case Op::bcctr: {
            const std::string c = condition(e);
            if (!c.empty()) e.line("if ({}) {{", c);
            if (e.i.op != Op::bc) indirect(e);
            else if (e.i.link()) call(e, e.unit.branch_target(e.i));
            else go(e, e.unit.branch_target(e.i));
            if (!c.empty()) e.line("}}");
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
