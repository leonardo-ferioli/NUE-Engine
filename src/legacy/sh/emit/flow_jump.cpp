// Jumps, calls, returns and their delay slots. The order of a delayed jump is always the same: what decides it (T, the register, PR, what `rte` takes back) is read into a local, a call writes PR, the instruction in the
// slot runs, then the jump uses the local. So a slot that changes T, the register or PR does not change where the jump goes, and the slot of a call sees the new PR.
//
// The shape of the driver, one text for each jump with the slot inside it, is after BlueStingerRecomp (github.com/DCRecomp/BlueStingerRecomp, commit 13b7b8f, translator/codegen/codegen.cpp, MIT, Copyright (c) 2026 Blue
// Stinger Recompiled contributors; ../licenses/DCRecomp__BlueStingerRecomp.txt).
#include "emit/flow_function.hpp"

namespace nue::legacy::sh::recomp {

static std::string reg(unsigned n) { return "ctx.r[" + std::to_string(n) + "]"; }
static std::string label_of(uint32_t address) { return "loc_" + hex(address).substr(2); }

const JumpTable* FunctionWriter::table_of(uint32_t jump) const {
    for (const JumpTable& t : function_.tables) if (t.jump == jump) return &t;
    return nullptr;
}

const std::string* FunctionWriter::function_at(uint32_t address) const {
    const GuestFunction* f = analysis_.resolve(program_, index_, address);
    return f ? &names_.of(size_t(f - analysis_.functions.data())) : nullptr;
}

Lines FunctionWriter::stop(uint32_t address, const std::string& why) {
    return {"ctx.pc = " + hex_u(address) + ";", "SH_UNIMPLEMENTED(" + hex(address) + ", \"" + why + "\");", "return;"};
}

Lines FunctionWriter::go(uint32_t from, uint32_t to) {
    Lines out;
    const uint32_t here = code_address(program_, function_.section, to);
    if (starts_.count(here)) {
        if (config_.checkpoints && here <= from) out = back(from, here);
        else spend(out);
        out.push_back("goto " + label_of(here) + ";");
        return out;
    }
    spend(out);
    if (function_.nowhere.count(here) || function_.nowhere.count(to)) append(out, stop(to, "the program goes on where there is no code"));
    else if (const std::string* f = function_at(to)) out.push_back("SH_TAIL_CALL(" + *f + ", " + hex(to) + ")");
    else out.push_back("SH_JUMP_INDIRECT(" + hex_u(to) + ")");
    return out;
}

Lines FunctionWriter::slot(const Instruction& i, uint32_t destination) {
    Instruction s = at(i.address + 2);
    Lines out = hook(s.address);
    const bool relative = s.is(isa::kPcRelative);
    const char* why = nullptr;
    if (s.is(isa::kNotInSlot)) why = "a jump or a trap in a delay slot";
    else if (relative && program_.profile == Profile::sh4) why = "an instruction that counts from the program counter in a delay slot, which the SH-4 refuses";
    if (why) {
        problems_.add(s.address, why);
        if (config_.allow_unresolved) out.push_back("{ ctx.pc = " + hex_u(s.address) + "; SH_UNIMPLEMENTED(" + hex(s.address) + ", \"" + why + "\"); SH_EXPECT(" + hex(s.address) + ") }");
        return out;
    }
    if (s.op == Op::sleep) return out;                           // sleep_before() has it
    if (s.op == Op::pref) { out.push_back("SH_PREF_SLOT(" + reg(s.n) + ")"); return out; }
    unit_.next = i.address + 4;
    unit_.slot_pc = relative && destination ? destination - 2 : 0;
    unit_.slot_target = relative && !destination ? "target" : "";
    append(out, translated(s));
    unit_.slot_pc = 0;
    unit_.slot_target.clear();
    if (s.op == Op::ldc_sr || s.op == Op::ldc_l_sr) out.push_back("SH_SR_WRITTEN_SLOT()");
    return out;
}

// `sleep` in a delay slot: the processor stops with the jump already done, so what wakes it comes back to the destination. The host gets that address, and whoever runs this function goes on from what it leaves.
Lines FunctionWriter::sleep_before(const std::string& destination) {
    Lines out;
    spend(out);
    append(out, {"ctx.pc = " + destination + ";", "SH_HOST(ctx.host->sleep(ctx, base))", "return;"});
    return out;
}

Lines FunctionWriter::conditional(const Instruction& i) {
    const bool delayed = i.is(isa::kDelayed), when_set = i.op == Op::bt || i.op == Op::bt_s;
    if (!delayed) return {(when_set ? "if (ctx.t) " : "if (!ctx.t) ") + in_braces(go(i.address, i.target()))};
    const std::string test = when_set ? "if (t) " : "if (!t) ";
    const uint32_t to = i.target(), next = i.address + 4;
    Lines out = {"const uint32_t t = ctx.t;"};
    if (sleeps_in_slot(i)) {
        append(out, slot(i, to));                                // a hook, if there is one
        out.push_back(test + in_braces(sleep_before(hex_u(to))));
        append(out, sleep_before(hex_u(next)));
        return {in_braces(out)};
    }
    if (at(i.address + 2).is(isa::kPcRelative)) {                // the SH-2: the program counter of the slot is the one of the way that is taken
        Lines taken = slot(i, to);
        append(taken, go(i.address, to));
        out.push_back(test + in_braces(taken));
        append(out, slot(i, i.address + 4));                     // what follows the slot is where the program goes on: that address + 2 is the slot's own + 4
        return {in_braces(out)};
    }
    append(out, slot(i, to));
    out.push_back(test + in_braces(go(i.address, to)));
    return {in_braces(out)};
}

Lines FunctionWriter::call(const Instruction& i) {
    const uint32_t back = i.address + 4;
    const bool direct = i.op == Op::bsr;
    Lines out;
    if (i.op == Op::jsr) out.push_back("const uint32_t target = " + reg(i.m) + ";");
    if (i.op == Op::bsrf) out.push_back("const uint32_t target = " + hex_u(back) + " + " + reg(i.m) + ";");
    out.push_back("ctx.pr = " + hex_u(back) + ";");
    append(out, slot(i, direct ? i.target() : 0));
    if (sleeps_in_slot(i)) {
        append(out, sleep_before(direct ? hex_u(i.target()) : "target"));
    } else if (direct) {
        spend(out);
        const std::string* f = function_at(i.target());
        out.push_back(f ? "SH_CALL(" + *f + ", " + hex(i.target()) + ", " + hex(back) + ")" : "SH_CALL_INDIRECT(" + hex_u(i.target()) + ", " + hex(back) + ")");
    } else {
        spend(out);
        const auto known = function_.targets.find(i.address);
        const std::string* f = known == function_.targets.end() ? nullptr : function_at(known->second);
        out.push_back(f ? "SH_CALL_EXPECTED(" + *f + ", " + hex(known->second) + ", target, " + hex(back) + ")" : "SH_CALL_INDIRECT(target, " + hex(back) + ")");
    }
    pending_ = 0;
    return {in_braces(out)};
}

// The places of the function that the table names; anything else is an ordinary jump.
Lines FunctionWriter::table(const Instruction& i, const JumpTable& t) {
    Lines out;
    spend(out);
    pending_ = 0;
    std::string text = "switch (target" + (t.view ? " - " + hex_u(t.view) : std::string()) + ") {";
    std::set<uint32_t> written;
    for (uint32_t to : t.targets) {
        if (!starts_.count(to) || !written.insert(to).second) continue;
        Lines way = go(i.address, to);
        text += "\n    case " + hex_u(to) + ":";
        for (const std::string& l : way) text += " " + l;
    }
    text += "\n    default: SH_SWITCH_MISS(" + hex(i.address) + ", target)\n}";
    out.push_back(std::move(text));
    return out;
}

Lines FunctionWriter::through_register(const Instruction& i) {
    Lines out = {"const uint32_t target = " + (i.op == Op::braf ? hex_u(i.address + 4) + " + " : std::string()) + reg(i.m) + ";"};
    append(out, slot(i, 0));
    if (sleeps_in_slot(i)) { append(out, sleep_before("target")); return {in_braces(out)}; }
    if (const JumpTable* t = table_of(i.address); t && !t->targets.empty()) { append(out, table(i, *t)); return {in_braces(out)}; }
    // One place, if the register holds what the analysis thinks.
    const auto known = function_.targets.find(i.address);
    if (known != function_.targets.end() && (starts_.count(code_address(program_, function_.section, known->second)) || function_at(known->second)))
        out.push_back("if (target == " + hex_u(known->second) + ") " + in_braces(go(i.address, known->second)));
    spend(out);
    out.push_back("SH_JUMP_INDIRECT(target)");
    return {in_braces(out)};
}

Lines FunctionWriter::leave(const Instruction& i) {
    Lines out = {i.op == Op::rte ? "const uint32_t target = SH_LEAVE_EXCEPTION();" : "const uint32_t target = ctx.pr;"};
    append(out, slot(i, 0));
    if (sleeps_in_slot(i)) { append(out, sleep_before("target")); return {in_braces(out)}; }
    spend(out);
    out.push_back("SH_RETURN(target)");
    return {in_braces(out)};
}

Lines FunctionWriter::jump(const Instruction& i) {
    if (i.is(isa::kConditional)) return conditional(i);
    if (i.is(isa::kCall)) return call(i);
    if (i.is(isa::kReturn)) return leave(i);
    if (i.is(isa::kIndirect)) return through_register(i);
    Lines out = slot(i, i.target());                             // bra
    append(out, sleeps_in_slot(i) ? sleep_before(hex_u(i.target())) : go(i.address, i.target()));
    return out;
}

}  // namespace nue::legacy::sh::recomp
