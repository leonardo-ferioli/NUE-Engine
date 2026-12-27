// Owner: package ppc-core. BO: 0x10 ignore the condition, 0x08 the value it must have, 0x04 leave CTR alone, 0x02 go when CTR has become 0.
//
// What a branch becomes. Inside the function: `goto`. To another function: a tail call, which leaves nothing on the host's stack. A call: a call. Through LR:
// `return`, because that is what compilers use it for; through CTR: the table. A flat function (flat.cpp) looks at LR and CTR instead.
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

bool inside(const Emitter& e, uint32_t address) { return address - e.fn.address < e.fn.size && !e.unit.external(address); }

// Before a jump that may go back. Any loop of the guest passes here: it has a jump to a lower address, or one through CTR or LR.
void poll(Emitter& e) { if (e.options.poll_loops) e.line("PPC_LOOP();"); }

// The function to call for an address: the one that starts there, or a flat one that can be entered there, which reads the address in ctx.target. Null: none.
const Function* reach(Emitter& e, uint32_t to) {
    const Function* f = e.unit.function_at(to);
    if (!f) {
        f = e.unit.function_around(to);
        if (!f || !f->flat || !f->entries.contains(to)) return nullptr;
        e.line("ctx.target = {};", e.place(to));
    }
    return f;
}

void unresolved(Emitter& e, const char* what, uint32_t to) {
    e.problem("{} to {:08X}, where no function starts", what, to);
    e.stop("UnresolvedBranch", e.i.address, fmt::format("to {:08X}", to));
}

std::string linked_target(Emitter& e) { return fmt::format("PPC_LINKED_TARGET({})", e.place(e.i.address)); }

void call(Emitter& e, uint32_t to) {                                                // LR is written already
    if (e.unit.linked.contains(e.i.address)) return e.line("PPC_CALL_INDIRECT_FUNC({});", linked_target(e));
    if (to == e.i.address + 4) return;                                              // bl .+4 reads the program counter
    if (e.fn.flat && inside(e, to)) {
        if (to <= e.i.address) poll(e);
        return e.line("goto loc_{:X};", to);                                        // and blr comes back through the switch at the end
    }
    std::string how;
    if (e.unit.external(to)) how = fmt::format("PPC_CALL_INDIRECT_FUNC({})", e.place(to));
    else if (const Function* f = reach(e, to)) how = fmt::format("PPC_CALL_FUNC({})", f->name);
    else return unresolved(e, "a call", to);
    if (e.unit.returning_twice.contains(to)) e.line("PPC_SAVE_CALL({});", how);
    else e.line("{};", how);
}

void jump_table(Emitter& e, const JumpTable& table) {
    const bool by_index = table.reg < 32;
    e.line("switch ({}) {{", by_index ? fmt::format("{}.u32", e.r(table.reg)) : e.switched(fmt::format("({}.u32 & ~3u)", e.ctr())));
    std::set<uint32_t> seen;
    for (size_t k = 0; k < table.labels.size(); ++k) {
        const uint32_t to = table.labels[k];
        if (!by_index && !seen.insert(to).second) continue;
        e.line("case 0x{:X}:", by_index ? uint32_t(k) : e.constant(to));
        go_to(e, to);
    }
    e.line("default: PPC_STOP(SwitchMiss, {}, \"\");", e.place(e.i.address));
    e.line("}}");
}

void jump(Emitter& e) {                                                             // bclr, bcctr
    const bool to_ctr = e.i.op == Op::bcctr;
    if (to_ctr)
        if (const auto t = e.unit.jump_tables.find(e.i.address); t != e.unit.jump_tables.end()) return jump_table(e, t->second);
    if (e.fn.flat) return flat_jump(e, to_ctr ? e.ctr() + ".u32" : "uint32_t(ctx.lr)", to_ctr);
    if (!to_ctr) return leave(e);
    poll(e);
    e.line("{}", tail_call(e, fmt::format("{}.u32 & ~3u", e.ctr())));
}
}  // namespace

std::string tail_call(Emitter& e, const std::string& address) {
    // A function that called setjmp keeps its frame for the call: the compiler does not promise the other in such a function.
    return e.fn.saves ? fmt::format("PPC_LEAVE_SAVES(); PPC_CALL_INDIRECT_FUNC({}); return;", address) : fmt::format("PPC_TAIL_CALL_INDIRECT_FUNC({});", address);
}

void leave(Emitter& e) {
    if (e.fn.saves) e.line("PPC_LEAVE_SAVES();");
    e.line("return;");
}

void go_to(Emitter& e, uint32_t to) {
    if (to <= e.i.address) poll(e);
    if (inside(e, to)) return e.line("goto loc_{:X};", to);
    if (e.unit.returning_twice.contains(to) && !e.unit.returning_twice.contains(e.fn.address))
        e.problem("a jump to {:08X}, which returns twice (save_context): the place it would come back to is gone", to);
    if (e.unit.external(to)) return e.line("{}", tail_call(e, e.place(to)));
    const Function* f = reach(e, to);
    if (!f) return unresolved(e, "a branch", to);
    if (e.fn.saves) e.line("PPC_LEAVE_SAVES(); PPC_CALL_FUNC({}); return;", f->name);
    else e.line("PPC_TAIL_CALL_FUNC({});", f->name);
}

bool emit_branch(Emitter& e) {
    const uint32_t next = e.i.address + 4;
    const bool link = e.i.link();
    switch (e.i.op) {
        case Op::b:
            if (link) { e.line("ctx.lr = {};", e.place(next)); call(e, e.unit.branch_target(e.i)); }
            else if (e.unit.linked.contains(e.i.address)) { poll(e); e.line("{}", tail_call(e, linked_target(e))); }
            else go_to(e, e.unit.branch_target(e.i));
            return true;
        case Op::bc:
        case Op::bclr:
        case Op::bcctr: {
            const bool to_register = e.i.op != Op::bc;
            if (e.i.op == Op::bcctr && !(e.i.rd() & 4)) {
                e.problem("{}: counting CTR, which holds the target, is an invalid form", text(e.i));
                e.stop("Unimplemented", e.i.address, text(e.i));
                return true;
            }
            const std::string c = condition(e);
            if (link) {
                // LR gets the next address whether the branch is taken or not, and blrl goes where LR pointed before.
                if (to_register) e.line("{{ const uint32_t to = {} & ~3u;", e.i.op == Op::bcctr ? e.ctr() + ".u32" : "uint32_t(ctx.lr)");
                e.line("ctx.lr = {};", e.place(next));
            }
            if (!c.empty()) e.line("if ({}) {{", c);
            if (to_register) {
                if (!link) jump(e);
                else if (e.fn.flat) flat_call(e, "to");
                else e.line("PPC_CALL_INDIRECT_FUNC(to);");
            } else if (link) call(e, e.unit.branch_target(e.i));
            else if (e.unit.linked.contains(e.i.address)) { poll(e); e.line("{}", tail_call(e, linked_target(e))); }
            else go_to(e, e.unit.branch_target(e.i));
            if (!c.empty()) e.line("}}");
            if (link && to_register) e.line("}}");
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
