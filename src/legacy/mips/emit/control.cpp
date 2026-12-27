// What transfers control. The order is the hardware's: the jump reads its registers and decides, a linking jump writes the link register, the instruction in the delay slot runs, control goes over.
#include "emit/flow_writer.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp {

static std::string label_name(uint32_t at) {
    char text[16];
    std::snprintf(text, sizeof text, "loc_%08X", at);
    return text;
}

FunctionWriter::Flow FunctionWriter::transfer(const Instruction& i, unsigned late) {
    hook(i);
    comment(text_.size(), i);
    const Instruction* s = slot_of(i.address);
    if (!s) unit_->problem(i, "the delay slot of this jump lies outside its function");
    if (s && s->valid && s->transfers()) return branch_in_slot(i, *s, late);
    if (i.jump_register()) return pointer(i, late);
    if (i.links()) return link(i, late);
    return branch(i, late);
}

std::string FunctionWriter::condition(const Instruction& i, unsigned late) {
    if (i.jump()) return "true";
    std::string text;
    unit_->late_register = late;
    const bool known = condition_integer(*unit_, i, &text) || condition_fpu(*unit_, i, &text) || condition_vu0(*unit_, i, &text) || condition_vfpu(*unit_, i, &text);
    unit_->late_register = 0;
    if (known) return text;
    unit_->problem(i, "no translation for the condition of " + i.text());
    if (layout_.config.allow_unresolved) unit_->line("MIPS_UNIMPLEMENTED(%s, \"%s\");", place(i.address).c_str(), i.text().c_str());
    return "false";
}

std::string FunctionWriter::handing_over(const std::string& statement) const { return counts_ ? "{ MIPS_SPEND() " + statement + " }" : statement; }

// ---------------------------------------------------------------------------------------------------- where a jump goes
std::string FunctionWriter::leave(uint32_t from, uint32_t target, const Instruction* i, unsigned loaded) {
    if (inside(target)) {
        std::string go;
        if (loaded && reads_old(target, loaded)) {
            uses_late_ = true;
            go = "late_ = old_; goto " + late_label(target, loaded) + ";";
        } else {
            want(target, true);
            go = "goto " + label_name(target) + ";";
        }
        if (counts_ && target <= from) {
            goes_elsewhere_ = true;
            want(target);                                                // a checkpoint names a label
            return "{ MIPS_LOOP(" + place(target) + ") " + go + " }";
        }
        return go.compare(0, 5, "goto ") ? "{ " + go + " }" : go;
    }
    if (loaded) early(from + 4, target, i, loaded);
    goes_elsewhere_ = true;
    const Layout::Target t = layout_.target(index_, target, i);
    switch (t.kind) {
    case Layout::Target::Kind::function: return handing_over("MIPS_TAIL_CALL(" + layout_.call(t.index) + ", " + t.address + ")");
    case Layout::Target::Kind::import: return "{ " + std::string(counts_ ? "MIPS_SPEND() " : "") + "ctx.pc = " + t.address + "; MIPS_LEAVE_TO(" + layout_.config.prefix + "import_slots[" + std::to_string(t.index) + "]) }";
    case Layout::Target::Kind::table: break;
    }
    if (i && !checked_ && layout_.middle(target)) unit_->problem(*i, "goes to an address where no function begins, and only code made with checked_returns can be entered in the middle");
    return handing_over("MIPS_JUMP_INDIRECT(" + t.address + ")");
}

std::string FunctionWriter::call(const Instruction& i, uint32_t target, uint32_t back) {
    goes_elsewhere_ = true;
    const Layout::Target t = layout_.target(index_, target, &i);
    const std::string to = place(back);
    switch (t.kind) {
    case Layout::Target::Kind::function: return handing_over("MIPS_CALL(" + layout_.call(t.index) + ", " + t.address + ", " + to + ")");
    case Layout::Target::Kind::import: return handing_over("MIPS_CALL_IMPORT(" + layout_.config.prefix + "import_slots, " + std::to_string(t.index) + ", " + t.address + ", " + to + ")");
    case Layout::Target::Kind::table: break;
    }
    if (!checked_ && layout_.middle(target)) unit_->problem(i, "calls an address where no function begins, and only code made with checked_returns can be entered in the middle");
    return handing_over("MIPS_CALL_INDIRECT(" + t.address + ", " + to + ")");
}

void FunctionWriter::set_link(unsigned reg, uint32_t back) { unit_->write32(reg, place(back)); }

// ---------------------------------------------------------------------------------------------------- b, b<condition>, j
FunctionWriter::Loop FunctionWriter::loop(const Instruction& i) const {
    const uint32_t target = i.target();
    if (!inside(target) || target > i.address) return Loop::no;
    Loop kind = Loop::idle;
    const auto look = [&](uint32_t at) {
        const Instruction& c = code(at);
        if (!c.valid || c.transfers() || may_leave(c)) return false;
        if (!c.nop() || layout_.config.hooks.count(at)) kind = Loop::endless;
        return true;
    };
    for (uint32_t at = target; at != i.address; at += 4) if (!look(at)) return Loop::no;
    if (slot_of(i.address) && !look(i.address + 4)) return Loop::no;
    return kind;
}

FunctionWriter::Flow FunctionWriter::branch(const Instruction& i, unsigned late) {
    Unit& u = *unit_;
    const uint32_t at = i.address, target = i.target(), after = at + 8;
    const std::string when = condition(i, late);
    const bool always = when == "true", never = when == "false";
    const Instruction* s = slot_of(at);
    const unsigned loaded = s ? loaded_by(*s) : 0;

    if (always) {
        const Loop kind = loop(i);
        if (kind == Loop::idle && counts_) {
            goes_elsewhere_ = true;
            want(target, true);
            slot(at, target);
            u.line("MIPS_IDLE(%s) goto %s;", place(target).c_str(), label_name(target).c_str());
        } else if (loaded && inside(target) && reads_old(target, loaded)) {
            u.line("{");
            ++u.indent;
            keep_old(loaded);
            slot(at, target);
            u.line("%s", leave(at, target, &i, loaded).c_str());
            --u.indent;
            u.line("}");
        } else {
            slot(at, target);
            // The compiler may assume that a loop without effects ends, and take it away. A checkpoint is an effect; without them the fence is one.
            if (kind != Loop::no && !counts_) u.line("MIPS_SYNC();");
            u.line("%s", leave(at, target, &i, loaded).c_str());
        }
        reachable_ = false;
        return {after, 0, true};
    }
    if (i.likely()) {                                                    // the slot runs only when the branch is taken
        if (!never) {
            const Constants before = constants_;
            u.line("if (%s) {", when.c_str());
            ++u.indent;
            slot(at, target);
            u.line("%s", leave(at, target, &i, loaded).c_str());
            --u.indent;
            u.line("}");
            constants_ = before;
        }
        return {after, 0, true};
    }

    // Both ways run the slot. What it changes comes too late for the condition.
    const unsigned leaves = loaded && reads_old(after, loaded) ? loaded : 0;
    if (leaves) uses_late_ = true;
    if (never) {
        if (leaves) u.line("late_ = lo32(ctx.r[%u]);", leaves);
        slot(at, after);
        return {after, leaves, true};
    }
    if (!s || (s->nop() && !layout_.config.hooks.count(s->address))) {
        slot(at, after);
        u.line("if (%s) %s", when.c_str(), leave(at, target, &i, 0).c_str());
        return {after, 0, true};
    }
    if (may_leave(*s)) {                                                 // the host is told where the program goes on: that depends on the branch
        u.line("if (%s) {", when.c_str());
        ++u.indent;
        slot(at, target);
        u.line("%s", leave(at, target, &i, 0).c_str());
        --u.indent;
        u.line("}");
        slot(at, after);
        return {after, 0, true};
    }
    u.line("{");
    ++u.indent;
    u.line("const bool taken_ = %s;", when.c_str());
    if (loaded && (leaves || (inside(target) && reads_old(target, loaded)))) keep_old(loaded);
    slot(at, after);
    u.line("if (taken_) %s", leave(at, target, &i, loaded).c_str());
    if (leaves) u.line("late_ = old_;");
    --u.indent;
    u.line("}");
    return {after, leaves, true};
}

// ---------------------------------------------------------------------------------------------------- jal, b<condition>al
FunctionWriter::Flow FunctionWriter::link(const Instruction& i, unsigned late) {
    Unit& u = *unit_;
    const uint32_t at = i.address, target = i.target(), after = at + 8;
    const std::string when = condition(i, late);
    const bool always = when == "true", never = when == "false";
    const Instruction* s = slot_of(at);
    const unsigned loaded = s ? loaded_by(*s) : 0;

    // `bal` to the instruction after its slot asks where the code is: control goes on there anyway. To another place of the same function where none begins it is a jump that writes ra.
    const bool onwards = target == after, jump = !onwards && inside(target) && target != begin_;
    if ((onwards || never) && !(i.likely() && !always)) {
        const unsigned leaves = loaded && reads_old(after, loaded) ? loaded : 0;
        set_link(31, after);
        if (leaves) { uses_late_ = true; u.line("late_ = lo32(ctx.r[%u]);", leaves); }
        slot(at, after);
        return {after, leaves, true};
    }
    if (never) { set_link(31, after); return {after, 0, true}; }

    const auto go = [&] { return onwards ? std::string() : jump ? leave(at, target, &i, loaded) : call(i, target, after); };
    if (!onwards && !jump) {
        if (checked_) want(after);
        if (loaded) early(at + 4, target, &i, loaded);
    }
    const bool keep = jump && loaded && reads_old(target, loaded);
    if (always) {
        set_link(31, after);
        if (keep) { u.line("{"); ++u.indent; keep_old(loaded); }
        slot(at, target);
        u.line("%s", go().c_str());
        if (keep) { --u.indent; u.line("}"); }
        if (jump) reachable_ = false;
    } else {
        // The register is compared before the link is written: it may be ra. The link is written whether the branch is taken or not.
        u.line("{");
        ++u.indent;
        u.line("const bool taken_ = %s;", when.c_str());
        set_link(31, after);
        if (keep) keep_old(loaded);
        if (i.likely()) {
            u.line("if (taken_) {");
            ++u.indent;
            slot(at, target);
            if (!onwards) u.line("%s", go().c_str());
            --u.indent;
            u.line("}");
        } else {
            slot(at, target);
            u.line("if (taken_) %s", go().c_str());
            if (loaded && reads_old(after, loaded)) early_.push_back(at + 4);
        }
        --u.indent;
        u.line("}");
    }
    constants_.forget();
    return {after, 0, true};
}

// ---------------------------------------------------------------------------------------------------- jr, jalr
void FunctionWriter::jump_table(const JumpTable& table, unsigned loaded) {
    Unit& u = *unit_;
    const ProgramSection& s = layout_.program.sections[function_.section];
    // The table holds addresses as the loader left them. Where the section can be loaded anywhere, they are compared by their distance from its start.
    if (s.relocatable) u.line("switch (target_ - %s) {", place(s.address).c_str());
    else u.line("switch (target_) {");
    for (const uint32_t target : table.targets) u.line("case 0x%08Xu: %s", s.relocatable ? target - s.address : target, leave(table.jump, target, nullptr, loaded).c_str());
    u.line("default: MIPS_SWITCH_MISS(%s, target_)", place(table.jump).c_str());
    u.line("}");
}

FunctionWriter::Flow FunctionWriter::pointer(const Instruction& i, unsigned late) {
    Unit& u = *unit_;
    const uint32_t at = i.address, after = at + 8;
    const bool links = i.links() && i.rd() != 0;                         // jalr $0 is a jr
    const JumpTable* table = nullptr;
    if (!links) for (const JumpTable& t : function_.tables) if (t.jump == at) table = &t;
    const bool returns = !links && !table && (i.rs() == 31 || function_.returns.count(at));
    const Instruction* s = slot_of(at);
    const unsigned loaded = s ? loaded_by(*s) : 0;
    if (loaded && !table) early_.push_back(at + 4);

    if (returns && i.rs() != late && (!s || leaves_alone(*s, i.rs()))) {                                // the usual one
        slot(at, after);
        u.line("%s", handing_over("MIPS_RETURN(" + Unit::gpr32(i.rs()) + ")").c_str());
        reachable_ = false;
        return {after, 0, true};
    }
    u.late_register = late;
    const std::string target = u.read32(i.rs());
    u.late_register = 0;
    u.line("{");
    ++u.indent;
    u.line("const uint32_t target_ = %s;", target.c_str());              // before the link and the slot, which may write the register
    if (links) set_link(i.rd(), after);
    bool keep = false;
    if (table && loaded) for (const uint32_t t : table->targets) keep = keep || (inside(t) && reads_old(t, loaded));
    if (keep) keep_old(loaded);
    slot(at, after, "target_");
    if (links) {
        goes_elsewhere_ = true;
        if (checked_) want(after);
        u.line("%s", handing_over("MIPS_CALL_INDIRECT(target_, " + place(after) + ")").c_str());
    } else if (returns) {
        u.line("%s", handing_over("MIPS_RETURN(target_)").c_str());
    } else if (table) {
        jump_table(*table, loaded);
    } else {
        goes_elsewhere_ = true;
        u.line("%s", handing_over(checked_ ? "MIPS_GO(target_)" : "MIPS_JUMP_INDIRECT(target_)").c_str());
    }
    --u.indent;
    u.line("}");
    constants_.forget();
    if (!links) reachable_ = false;
    return {after, 0, true};
}

// ---------------------------------------------------------------------------------------------------- a branch in the delay slot of another
// The architecture leaves it open. On a PlayStation 2 (ps2autotests, cpu/ee/branchdelay) both are carried out: when the first one is taken, one instruction runs at its target, as the delay slot of the second one,
// and then the second one's target follows. It is a problem all the same: almost always it means that data was taken for code. With allow_unresolved the text does what the hardware did.
FunctionWriter::Flow FunctionWriter::branch_in_slot(const Instruction& i, const Instruction& second, unsigned late) {
    Unit& u = *unit_;
    unit_->problem(second, "a branch in the delay slot of a branch");
    const uint32_t at = i.address, first = i.jump_register() ? 0 : i.target();
    const auto plain = [](const Instruction& b) { return !b.jump_register() && !b.links() && !b.likely(); };
    const Instruction* between = plain(i) && plain(second) && inside(first) ? &code(first) : nullptr;
    if (!between || !between->valid || between->transfers() || may_leave(*between)) {
        if (layout_.config.allow_unresolved) u.line("MIPS_UNIMPLEMENTED(%s, \"a branch in the delay slot of a branch\");", place(second.address).c_str());
        u.line("MIPS_RETURN(lo32(ctx.r[31]))");
        reachable_ = false;
        return {at + 8, 0, true};
    }
    const std::string when = condition(i, late), also = condition(second, 0);
    u.line("if (%s) {", when.c_str());
    ++u.indent;
    u.line("if (%s) {", also.c_str());
    ++u.indent;
    const Constants before = constants_;
    u.set_next(second.target());
    one(*between);
    constants_ = before;
    u.line("%s", leave(second.address, second.target(), &second, 0).c_str());
    --u.indent;
    u.line("}");
    u.line("%s", leave(at, first, &i, 0).c_str());
    --u.indent;
    u.line("}");
    if (when == "true") reachable_ = false;
    return {at + 4, 0, true};                                            // not taken: the second one is an ordinary branch
}

}  // namespace nue::legacy::mips::recomp
