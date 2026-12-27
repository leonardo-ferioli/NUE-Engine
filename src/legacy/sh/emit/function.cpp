#include "emit/flow_function.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::sh::recomp {

void translate(Unit& unit, const Instruction& i) {
    using Emit = bool (*)(Unit&, const Instruction&);
    static constexpr Emit groups[] = {emit_integer, emit_memory, emit_system, emit_fpu, emit_vector};
    if (i.valid()) for (Emit emit : groups) if (emit(unit, i)) return;
    const std::string what = i.valid() ? "no translation for " + i.text() : i.text() + " is not an instruction of this processor";
    unit.problem(i, what);
    // The host may park the processor or send it elsewhere; when it does nothing the program goes on behind the instruction.
    if (unit.config.allow_unresolved) unit.line("{ ctx.pc = 0x%08Xu; SH_UNIMPLEMENTED(0x%08X, \"%s\"); SH_EXPECT(0x%08X) }", unsigned(i.address), unsigned(i.address), what.c_str(), unsigned(i.address));
}

static uint32_t length(const Instruction& i) { return i.is(isa::kDelayed) ? 4 : 2; }        // with its slot
static bool always_leaves(const Instruction& i) { return i.is(isa::kBranch) && !i.is(isa::kConditional) && !i.is(isa::kCall); }

Instruction FunctionWriter::at(uint32_t address) const {
    uint16_t word = 0;
    if (program_.read_half(function_.section, address, &word)) return isa::decode(address, word, program_.profile);
    Instruction nothing;
    nothing.address = address;
    return nothing;
}

// A jump from `from` to `to`, wherever that is.
void FunctionWriter::aim(uint32_t from, uint32_t to) {
    const uint32_t here = code_address(program_, function_.section, to);
    if (!starts_.count(here)) { passes_time_ = true; return; }
    labels_.insert(here);
    if (here <= from) passes_time_ = true;
}

// What has to be known before the first line: which instructions need a label. The analysis has named them, and every `goto` written here is among them; adding what this file itself jumps to means that a mistake on
// either side is code that is a little slower, and not code that does not compile.
void FunctionWriter::look() {
    for (const Block& b : function_.blocks) for (uint32_t a = b.address; a < b.end; a += length(at(a))) starts_.insert(a);
    labels_ = function_.labels;
    std::erase_if(labels_, [&](uint32_t a) { return !starts_.count(a); });
    if (function_.blocks.front().address != function_.address) labels_.insert(function_.address);
    for (uint32_t a : starts_) {
        const Instruction i = at(a);
        const bool stops = i.op == Op::trapa || i.op == Op::sleep || i.op == Op::pref || i.op == Op::ldc_sr || i.op == Op::ldc_l_sr;
        if ((stops || i.is(isa::kCall) || (i.is(isa::kConditional) && sleeps_in_slot(i))) && starts_.count(a + length(i))) labels_.insert(a + length(i));
        if (i.is(isa::kCall)) passes_time_ = true;
        if (!i.is(isa::kBranch) || i.is(isa::kCall) || i.is(isa::kReturn)) continue;
        if (!i.is(isa::kIndirect)) { aim(a, i.target()); continue; }
        const auto known = function_.targets.find(a);
        if (known != function_.targets.end()) { aim(a, known->second); continue; }
        passes_time_ = true;
        if (const JumpTable* t = table_of(a)) for (uint32_t to : t->targets) aim(a, to);
    }
    for (size_t b = 0; b < function_.blocks.size(); ++b) {
        const uint32_t end = function_.blocks[b].end;
        if (b + 1 < function_.blocks.size() && function_.blocks[b + 1].address == end) continue;
        uint32_t last = function_.blocks[b].address;
        while (last + length(at(last)) < end) last += length(at(last));
        if (!always_leaves(at(last))) aim(last, end);
    }
}

std::string FunctionWriter::write() {
    look();
    const std::string& name = names_.of(index_);
    uint32_t first = function_.address, last = function_.address;
    for (const Block& b : function_.blocks) { first = std::min(first, b.address); last = std::max(last, b.end); }
    out_ = "// " + hex(first).substr(2) + " to " + hex(last).substr(2) + ", " + std::to_string(starts_.size()) + " instructions\n";
    out_ += "SH_WEAK_FUNC(" + name + ") { SH_LEAVE_TO(" + name + "_original) }\n";
    out_ += "SH_FUNC(" + name + "_original) {\n    SH_ENTER(" + hex(function_.address) + ")\n";
    if (config_.checkpoints && passes_time_) out_ += "    SH_CHECKPOINT(" + hex(function_.address) + ", 0)\n";
    if (function_.blocks.front().address != function_.address) out_ += "    goto loc_" + hex(function_.address).substr(2) + ";\n";
    for (size_t b = 0; b < function_.blocks.size(); ++b) block(function_.blocks[b], b + 1 < function_.blocks.size() ? &function_.blocks[b + 1] : nullptr);
    out_ += "    SH_RESUME_BEGIN\n";
    for (uint32_t l : labels_) out_ += "    SH_RESUME_CASE(" + hex(l).substr(2) + ")\n";
    out_ += "    SH_RESUME_END\n}\n";
    return std::move(out_);
}

// Who comes from elsewhere has paid already, and who falls in pays before.
void FunctionWriter::label(uint32_t address) {
    if (!labels_.count(address)) return;
    Lines paid;
    spend(paid);
    for (const std::string& l : paid) out_ += "    " + l + "\n";
    pending_ = 0;
    out_ += "loc_" + hex(address).substr(2) + ":\n";
}

void FunctionWriter::block(const Block& b, const Block* next) {
    Instruction i;
    for (uint32_t a = b.address; a < b.end; a += length(i)) {
        i = at(a);
        label(a);
        instruction(i);
    }
    if (always_leaves(i)) { pending_ = 0; return; }
    if (next && next->address == b.end) return;
    for (const std::string& l : go(i.address, b.end)) out_ += "    " + l + "\n";
    pending_ = 0;
}

void FunctionWriter::instruction(const Instruction& i) {
    charge(i);
    Lines lines = hook(i.address);
    if (i.is(isa::kBranch)) append(lines, jump(i));
    else if (i.op == Op::trapa || i.op == Op::sleep || i.op == Op::pref || i.op == Op::ldc_sr || i.op == Op::ldc_l_sr) append(lines, stops_after(i));
    else {
        unit_.next = i.address + 2;
        unit_.slot_pc = 0;
        unit_.slot_target.clear();
        append(lines, translated(i));
    }
    put(i, lines);
}

// The guest's own text goes beside the first statement.
void FunctionWriter::put(const Instruction& i, const Lines& lines) {
    std::string comment = "// " + hex(i.address).substr(2) + ": " + i.text();
    if (i.is(isa::kDelayed)) comment += " ; " + at(i.address + 2).text();
    std::string text;
    for (const std::string& l : lines) {
        text += "    ";
        for (char c : l) { text += c; if (c == '\n') text += "    "; }
        text += '\n';
    }
    if (text.empty()) text = "    \n";
    const size_t end = text.find('\n');
    comment.insert(0, end < 96 ? 96 - end : 1, ' ');
    out_ += text.insert(end, comment);
}

Lines FunctionWriter::hook(uint32_t address) {
    const auto at = config_.hooks.find(address);
    if (at == config_.hooks.end()) return {};
    hooked_.insert(address);
    return {"{   // hook\n    " + at->second + "\n}"};
}

Lines FunctionWriter::translated(const Instruction& i) {
    buffer_.clear();
    translate(unit_, i);
    Lines out;
    for (size_t from = 0; from < buffer_.size();) {
        const size_t end = std::min(buffer_.find('\n', from), buffer_.size());
        const size_t begin = std::min(buffer_.find_first_not_of(' ', from), end);
        if (begin < end) out.push_back(buffer_.substr(begin, end - begin));
        from = end + 1;
    }
    return out;
}

}  // namespace nue::legacy::sh::recomp
