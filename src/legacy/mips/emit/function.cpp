#include "emit/flow_cost.hpp"
#include "emit/flow_writer.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp {

void translate(Unit& unit, const Instruction& i) {
    using Emit = bool (*)(Unit&, const Instruction&);
    static constexpr Emit groups[] = {emit_integer, emit_muldiv, emit_memory, emit_system, emit_gte, emit_fpu_vr4300, emit_fpu_allegrex, emit_fpu_r5900, emit_r5900, emit_mmi, emit_vu0, emit_allegrex, emit_vfpu};
    if (i.nop()) return;
    if (i.valid) for (Emit emit : groups) if (emit(unit, i)) return;
    unit.problem(i, i.valid ? "no translation for " + i.text() : "not an instruction of this processor");
    if (unit.config.allow_unresolved) unit.line("MIPS_UNIMPLEMENTED(%s, \"%s\");", unit.place(i.address).c_str(), i.valid ? i.text().c_str() : "a word that is no instruction");
}

static std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "%08X", v);
    return text;
}

FunctionWriter::FunctionWriter(const Layout& layout, size_t function, Problems& problems)
    : layout_(layout), function_(layout.analysis.functions[function]), index_(function), problems_(problems), checked_(layout.config.checked_returns), counts_(layout.config.checkpoints),
      begin_(function_.address), end_(function_.address + (function_.size & ~3u)) {
    // The words of the function's own section: overlays share addresses, so an address alone does not say which code it is.
    const ProgramSection& s = layout.program.sections[function_.section];
    code_.reserve((end_ - begin_) / 4);
    for (uint32_t at = begin_; at != end_; at += 4) {
        unsigned char raw[4] = {};
        const uint32_t offset = at - s.address;
        for (uint32_t k = 0; k < 4; ++k) if (offset + k < s.bytes.size()) raw[k] = s.bytes[offset + k];
        code_.push_back(decode(layout.program.profile, at, big_endian(layout.program.profile) ? load_guest<uint32_t, true>(raw) : load_guest<uint32_t, false>(raw)));
    }
    for (const uint32_t at : function_.labels) if (inside(at) && !(at & 3)) labels_.insert(at);
    if (checked_) labels_.insert(begin_);                                                               // MIPS_RESUME_AT goes there
}

std::string FunctionWriter::write() {
    do {
        grew_ = false;
        text_.clear();
        found_ = Problems();
        constants_.forget();
        copies_.clear();
        early_.clear();
        reachable_ = true;
        uses_late_ = goes_elsewhere_ = false;
        unit_.emplace(layout_.program, layout_.config, layout_.analysis, index_, text_, found_);
        unit_->layout = &layout_;
        unit_->constants = &constants_;
        body();
        run_on();
        copies();
    } while (grew_);

    // One problem for an address is enough: the analysis may have reported it, and an instruction that is written twice reports twice.
    std::set<uint32_t> known;
    if (!found_.list().empty()) for (const Problem& p : problems_.list()) known.insert(p.address);
    for (const Problem& p : found_.list()) if (known.insert(p.address).second) problems_.add(p.address, p.text);

    const std::string& name = layout_.name(index_);
    const std::string original = (function_.name.empty() ? "" : "::") + name + "_original";
    std::string out = "MIPS_WEAK_FUNC(" + name + ") { MIPS_LEAVE_TO(" + original + ") }\nMIPS_FUNC(" + name + "_original) {\n";
    if (counts_) out += "    int64_t spent_ = 0;\n";
    if (uses_late_) out += "    uint32_t late_ = 0;\n";
    if (checked_) out += "    MIPS_ENTER(0x" + hex(begin_) + ")\n";
    if (counts_ && goes_elsewhere_) out += "    MIPS_CHECKPOINT(" + place(begin_) + ", 0)\n";
    out += text_;
    if (checked_) {
        out += "    MIPS_RESUME_AT(" + hex(begin_) + ")";
        unsigned n = 0;
        for (const uint32_t at : labels_) if (at != begin_ && at != end_) out += (n++ % 8 ? " " : "\n    ") + std::string("MIPS_RESUME_CASE(") + hex(at) + ")";
        out += "\n    MIPS_RESUME_END\n";
    }
    return out + "}\n";
}

void FunctionWriter::body() {
    uint32_t at = begin_;
    unsigned late = 0;
    bool fresh = true;                                                   // a piece of code begins here: its cost is counted
    bool entered = false;                                                // control is here because of a jump that this text makes, whatever the analysis says about the place
    while (at < end_) {
        if (labels_.count(at)) {
            if (reachable_ && late) {
                // Whoever comes from above still has to read the old value here, whoever jumps here does not: this instruction is written twice.
                charge(cost_of(at));
                const Flow f = step(at, late);
                if (reachable_) go_on(f);
            }
            label(at);
            constants_.forget();
            reachable_ = fresh = true;
            entered = entered_.count(at) != 0;
            late = 0;
        }
        if (reachable_ && !entered && nothing_at(at)) {
            // The analysis stopped here: the call before does not come back and what follows it need not be code, or this is a word that no processor of this kind has.
            const Instruction& i = code(at);
            if (!i.valid) unit_->problem(i, "not an instruction of this processor");
            unit_->line("MIPS_UNIMPLEMENTED(%s, \"%s\");", place(at).c_str(), i.valid ? "what follows a call that does not return" : "a word that is no instruction");
            unit_->line("MIPS_RETURN(lo32(ctx.r[31]))");
            reachable_ = false;
        }
        if (!reachable_) { at += 4; entered = false; continue; }         // a table, a literal, padding: nothing goes there
        if (fresh) charge(piece(at));
        const Flow f = step(at, late);
        fresh = f.transfer;
        late = f.late;
        if (f.next == at + 8 && labels_.count(at + 4)) {
            // The delay slot is a label too: it is written again, as an instruction of its own, for those who jump to it.
            if (reachable_) go_on(f);
            reachable_ = false;
            late = 0;
            at += 4;
            continue;
        }
        at = f.next;
    }
}

void FunctionWriter::run_on() {
    if (labels_.count(end_)) {
        label(end_);
        reachable_ = true;
    }
    if (reachable_) unit_->line("%s", leave(end_ - 4, end_, nullptr, 0).c_str());
    reachable_ = false;
}

void FunctionWriter::copies() {
    for (size_t k = 0; k < copies_.size(); ++k) {                        // a copy can ask for another one
        const auto [at, reg] = copies_[k];
        text_ += "late_" + hex(at) + "_" + std::to_string(reg) + ":\n";
        constants_.forget();
        reachable_ = true;
        charge(cost_of(at));
        const Flow f = step(at, reg);
        if (reachable_) go_on(f);
    }
    reachable_ = false;
}

bool FunctionWriter::nothing_at(uint32_t at) const {
    for (const Range& r : function_.unreached) if (at - r.address < r.size) return true;
    return false;
}

void FunctionWriter::label(uint32_t at) { text_ += "loc_" + hex(at) + ":\n"; }

void FunctionWriter::want(uint32_t at, bool jumps_there) {
    if (!inside(at) && at != end_) return;
    if (labels_.insert(at).second) grew_ = true;
    if (jumps_there && entered_.insert(at).second) grew_ = true;
}

FunctionWriter::Flow FunctionWriter::step(uint32_t at, unsigned late) {
    const Instruction& i = code(at);
    if (i.valid && i.transfers()) return transfer(i, late);

    Unit& u = *unit_;
    u.set_next(at + 4);
    if (checked_ && may_leave(i)) want(at + 4);
    // A load whose value is not there yet for what follows (delay.cpp). When the same register is still on its way from the instruction before, late_ holds what both of them leave behind.
    const unsigned loaded = loaded_by(i);
    if (loaded && at + 4 == end_) early(at, end_, nullptr, loaded);
    const unsigned leaves = loaded && reads_old(at + 4, loaded) ? loaded : 0;
    u.late_register = late;
    if (leaves && leaves != late && late) {
        u.line("{");
        ++u.indent;
        keep_old(leaves);
        one(i);
        u.line("late_ = old_;");
        --u.indent;
        u.line("}");
    } else {
        if (leaves && leaves != late) u.line("late_ = lo32(ctx.r[%u]);", leaves);
        one(i);
    }
    u.late_register = 0;
    if (leaves) uses_late_ = true;
    if (i.valid && i.id == RABBITIZER_INSTR_ID_cpu_eret) {               // the host has put the address in ctx.pc
        u.line("return;");
        reachable_ = false;
    }
    return {at + 4, leaves, false};
}

void FunctionWriter::one(const Instruction& i) {
    hook(i);
    const size_t from = text_.size();
    translate(*unit_, i);
    comment(from, i);
    constants_.after(i, !unit_->relocated(i, RelocationType::high16).empty() || !unit_->relocated(i, RelocationType::low16).empty());
}

// Beside the text of the instruction when that is one line, before it otherwise.
void FunctionWriter::comment(size_t from, const Instruction& i) {
    constexpr size_t kColumn = 92;
    const std::string words = "// " + hex(i.address) + ": " + (i.valid ? i.text() : ".word 0x" + hex(i.word));
    const size_t end = text_.find('\n', from);
    if (end == std::string::npos || end + 1 != text_.size()) {
        text_.insert(from, std::string(size_t(unit_->indent) * 4, ' ') + words + "\n");
        return;
    }
    const size_t length = end - from;
    text_.insert(end, std::string(length < kColumn ? kColumn - length : 2, ' ') + words);
}

void FunctionWriter::hook(const Instruction& i) {
    const auto h = layout_.config.hooks.find(i.address);
    if (h == layout_.config.hooks.end()) return;
    unit_->line("{ %s", h->second.c_str());                              // the brace that closes it on a line of its own: the text may end in a comment
    unit_->line("}");
    constants_.forget();                                                 // it may change any register
}

void FunctionWriter::charge(unsigned cost) { if (counts_ && cost) unit_->line("spent_ += %u;", cost); }

unsigned FunctionWriter::cost_of(uint32_t at) const {
    const Instruction& i = code(at);
    const Instruction* s = i.valid && i.transfers() ? slot_of(at) : nullptr;
    return cycles(i) + (s ? cycles(*s) : 0);
}

unsigned FunctionWriter::piece(uint32_t at) const {
    unsigned cost = 0;
    for (const uint32_t first = at; at < end_ && (at == first || !labels_.count(at)); at += 4) {
        cost += cost_of(at);
        if (code(at).valid && code(at).transfers()) break;
    }
    return cost;
}

}  // namespace nue::legacy::mips::recomp
