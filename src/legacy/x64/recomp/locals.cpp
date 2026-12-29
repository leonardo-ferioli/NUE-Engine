// Registers in C++ variables (locals.h); why it is done this way: notes/speed.md.
//
// A variable is in two places, the context and `own`, and at every point one of them may be behind. Three things are worked out for each piece of the function:
//   Reader   what its text does: which variables it reads, writes for certain, may write; where it leaves; or that it needs the context itself (a call, a
//            helper that is not inlined), and what that changes there;
//   solve    dirty: which are newer in `own` than in the context, forwards; need: which have to be in `own`, backwards;
//   write    the copies: into `own` where a variable is read first or a way joins one on which it is there, into the context before somebody looks.
// Whoever adds a helper that takes the context has nothing to do here: a name that is not in kInlined gets the context, with everything in it.
#include "locals.h"
#include "../analyse/uses.h"
#include "lane_ops.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <iterator>
#include <unordered_map>

namespace nue::x64recomp {
namespace {

// Of variables: the general registers, the lower halves of the vector registers, their upper halves, the flags. The first 32 are those of register_of().
using Set = uint64_t;
constexpr Set bit(unsigned n) { return Set(1) << n; }
constexpr unsigned kLow = 16, kHigh = 32, kFlag = 48;
constexpr Set kGeneral = 0xFFFF, kLows = kGeneral << kLow, kHighs = kGeneral << kHigh, kVectors = kLows | kHighs;
struct FlagName { std::string_view name; uint32_t flag; };
constexpr FlagName kFlagNames[] = {{"cf", kCF}, {"pf", kPF}, {"af", kAF}, {"zf", kZF}, {"sf", kSF}, {"of", kOF}, {"df", kDF}};
constexpr Set kFlags = Set(0x7F) << kFlag, kEverything = kGeneral | kVectors | kFlags;

Set flags(uint32_t mask) {
    Set s = 0;
    for (unsigned i = 0; i < std::size(kFlagNames); ++i) if (mask & kFlagNames[i].flag) s |= bit(kFlag + i);
    return s;
}

}  // namespace

uint64_t kept_by(Abi abi) {
    constexpr uint64_t both = bit(3) | bit(5) | bit(12) | bit(13) | bit(14) | bit(15);
    return abi == Abi::Win64 ? both | bit(6) | bit(7) | uint64_t(0xFFC0) << kLow : both;
}

uint64_t register_of(const ZydisDecodedOperand& o) {
    if (o.type != ZYDIS_OPERAND_TYPE_REGISTER) return 0;
    switch (ZydisRegisterGetClass(o.reg.value)) {
    case ZYDIS_REGCLASS_GPR8: case ZYDIS_REGCLASS_GPR16: case ZYDIS_REGCLASS_GPR32: case ZYDIS_REGCLASS_GPR64:
        return bit(unsigned(ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LONG_64, o.reg.value) - ZYDIS_REGISTER_RAX));
    case ZYDIS_REGCLASS_XMM: case ZYDIS_REGCLASS_YMM: return bit(kLow + unsigned(ZydisRegisterGetId(o.reg.value)));
    default: return 0;
    }
}

namespace {

bool is_vex(const Decoded& d) { return d.info.encoding == ZYDIS_INSTRUCTION_ENCODING_VEX; }

// ---------------------------------------------------------------------------------------------------- what a piece does

struct Exit {
    size_t begin = 0, end = 0;               // of Part::text: a statement
    uint64_t target = kNone;                 // goto: which part; else it leaves the function
    Set visible = kEverything;               // and these can be read there
};

struct Part {
    std::string_view label, comment, original;
    std::string text;                        // with `own`
    std::vector<Exit> exits;
    bool context = false;                    // runs on the context: `original` is what is written
    bool falls = true;                       // goes on to the next part
    Set use = 0, def = 0, wrote = 0;         // of `own`: has to be there before; is written whatever was there before; may be written
    Set store = kEverything, changes = 0;    // with the context: what has to be there before; what is other there afterwards
    Set lost = 0;                            // values that nobody will read
    Set dirty = 0, need = 0;                 // before the part: newer than the context; must be there

    Set left() const { return (context ? dirty & ~store : dirty | wrote) & ~lost; }
};

struct Helper { std::string_view name; Set touches = 0; };             // the registers it reads and writes that its text does not show
constexpr Set kRax = bit(0), kRcx = bit(1), kRdx = bit(2), kRsp = bit(4), kRsi = bit(6), kRdi = bit(7);
// x64_<name>(c, ...): always inlined, so that `own` stays apart from memory.
constexpr Helper kInlined[] = {
    {"add"}, {"adc"}, {"sub"}, {"sbb"}, {"inc"}, {"dec"}, {"neg"}, {"and"}, {"or"}, {"xor"}, {"imul"}, {"mul", kRax | kRdx}, {"imul_pair", kRax | kRdx},
    {"flags_word", 0}, {"set_low_flags"}, {"set_flags_word", kFlags}, {"push64", kRsp}, {"pop64", kRsp}, {"push16", kRsp}, {"pop16", kRsp},
    {"shl"}, {"shr"}, {"sar"}, {"rol"}, {"ror"}, {"rcl"}, {"rcr"}, {"shld"}, {"shrd"}, {"bt"}, {"bts"}, {"btr"}, {"btc"}, {"bsf"}, {"bsr"},
    {"popcnt"}, {"lzcnt"}, {"tzcnt"}, {"andn"}, {"bextr"}, {"blsi"}, {"blsmsk"}, {"blsr"}, {"set_accumulator", kRax}, {"cmpxchg_equal", kRax},
    {"comiss"}, {"comisd"}, {"ptest"}, {"vptest256"}, {"vtestps128"}, {"vtestps256"}, {"vtestpd128"}, {"vtestpd256"},
    {"movs", kRsi | kRdi}, {"stos", kRax | kRdi}, {"lods", kRax | kRsi}, {"cmps", kRsi | kRdi}, {"scas", kRax | kRdi},
};
const Helper* inlined(std::string_view name) {
    if (!name.starts_with("x64_")) return nullptr;
    name.remove_prefix(4);
    for (const Helper& h : kInlined) if (h.name == name) return &h;
    return nullptr;
}
// Functions that take a vector register by its address and are not always inlined, by how their names begin; they can be template arguments too.
constexpr std::string_view kByAddress[] = {"x64_aes", "x64_pclmulqdq", "x64_maskmovdqu", "x64_vmaskmov_"};
// After these nothing in `own` is right, or nothing calculated from it: other code runs, or the rounding changes (notes/system.md). A name that is not a
// helper's is a function's.
constexpr std::string_view kChangeAll[] = {"x64_call", "x64_nonlocal", "x64_trap", "x64_syscall",
                                           "x64_ldmxcsr", "x64_fxrstor", "x64_xrstor", "x64_mode_barrier"};

// The status flags an instruction writes whatever its operands are; the others keep what they had, now and then or, where the manual leaves them undefined,
// always.
uint32_t flags_written_always(const Decoded& d) {
    const auto count = [&](unsigned operand) -> unsigned {             // of a shift; 0: none, or in cl
        if (operand >= d.info.operand_count || d.operands[operand].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) return 0;
        return unsigned(d.operands[operand].imm.value.u & (d.operands[0].size == 64 ? 63 : 31));
    };
    const uint32_t written = d.flags_written() & ~(d.info.cpu_flags ? uint32_t(d.info.cpu_flags->undefined) : 0u);
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_SHL: case ZYDIS_MNEMONIC_SHR: case ZYDIS_MNEMONIC_SAR: case ZYDIS_MNEMONIC_ROL: case ZYDIS_MNEMONIC_ROR:
        return count(1) != 0 ? written : 0;
    case ZYDIS_MNEMONIC_RCL: case ZYDIS_MNEMONIC_RCR: return count(1) == 1 ? written : 0;
    case ZYDIS_MNEMONIC_SHLD: case ZYDIS_MNEMONIC_SHRD: return count(2) != 0 ? written : 0;
    default: return written;
    }
}

class Reader {
public:
    Reader(const Program& program, const Function& function, const CalleeChanges& changes) : program_(program), function_(function), changes_(changes) {}
    bool read(const Piece& piece, Part& part);
    std::string why;

private:
    bool scan(std::string_view text);
    size_t token(std::string_view text, size_t i, char before);
    void vector_register(unsigned n);
    void leave_with_context(const Step& s);
    uint32_t passed_on(uint64_t rva) const {                           // as liveness.cpp has it: what a jump to another function lets that one read
        const Function* g = program_.function_at(rva);
        return g && g->host_symbol.empty() ? g->entry_flags : uint32_t(kStatusFlags);
    }

    const Program& program_;
    const Function& function_;
    const CalleeChanges& changes_;
    Decoded code_;
    const Piece* piece_ = nullptr;
    Part* part_ = nullptr;
    // of the piece being read
    std::vector<std::string_view> owners_;   // the name in front of each open parenthesis
    unsigned conditional_ = 0;               // open braces of an if or a switch
    Set assigned_ = 0;                       // by the statement being read: certain once it ends
    bool in_exit_ = false;                   // the statement being read is an Exit
    bool unknown_ = false, all_ = false;     // something here needs the context; and may do anything to it
    bool odd_ = false;                       // it leaves the function in a way that Exit does not describe
};

bool is_word(char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; }

// The function that the parenthesis at `at` belongs to, its template arguments left out: "x64_vex128" of x64_vex128<x64_pshufd<0x1b>>(.
std::string_view name_before(std::string_view text, size_t at) {
    size_t end = at;
    if (end != 0 && text[end - 1] == '>') {
        int depth = 0;
        do {
            --end;
            depth += text[end] == '>' ? 1 : text[end] == '<' ? -1 : 0;
        } while (end != 0 && depth != 0);
    }
    size_t begin = end;
    while (begin != 0 && is_word(text[begin - 1])) --begin;
    return text.substr(begin, end - begin);
}

bool Reader::read(const Piece& piece, Part& part) {
    piece_ = &piece;
    part_ = &part;
    part.label = piece.label;
    std::string_view text = piece.text;
    if (text.starts_with("    // ")) {
        part.comment = text.substr(0, text.find('\n') + 1);
        text.remove_prefix(part.comment.size());
    }
    part.original = text;
    const Step* s = piece.step;
    if (s && !decode(program_.image, s->rva, code_)) { why = "an instruction that does not decode twice"; return false; }
    part.falls = s && s->falls_through();
    if (!scan(text)) return false;

    const Flow flow = s ? s->flow : Flow::Jump;
    const bool calls = flow == Flow::Call || flow == Flow::CallIndirect;
    if (calls || flow == Flow::Return || flow == Flow::TailCall || flow == Flow::TailIndirect || flow == Flow::Stop) {
        leave_with_context(*s);
    } else if (unknown_) {
        part.context = true;
        part.changes = part.wrote | flags(code_.flags_written());
        for (unsigned i = 0; s && i < code_.info.operand_count; ++i) {
            const ZydisDecodedOperand& o = code_.operands[i];
            const uint64_t r = (o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0 ? register_of(o) : 0;
            part.changes |= r | (r & kLows) << (kHigh - kLow);
        }
        // rep movs and its kind: of the registers that count and point, the decoder names the memory behind them only
        if (code_.info.meta.category == ZYDIS_CATEGORY_STRINGOP) part.changes |= kRcx | kRsi | kRdi;
        if (flow == Flow::Next && (code_.is(ZYDIS_MNEMONIC_VZEROUPPER) || code_.is(ZYDIS_MNEMONIC_VZEROALL))) {
            part.store = 0;                  // what is in `own` need not go there first
            part.lost = part.changes = code_.is(ZYDIS_MNEMONIC_VZEROALL) ? kVectors : kHighs;
            all_ = false;
        }
        if (all_) part.changes = kEverything;
    } else if (odd_) {
        why = "a call or a return where none is expected";
        return false;
    } else if (s) {
        const uint32_t written = code_.flags_written(), live = s->live_flags | uint32_t(kDF), always = flags_written_always(code_);
        part.use |= flags(code_.flags_read() | (written & live & ~always));
        part.wrote |= flags(written & live);
        part.def |= flags(written & live & always);
        part.lost = flags(written & ~live);
    }
    if (!part.context) return true;
    for (const Exit& e : part.exits) if (e.target != kNone) { why = "a jump beside something that needs the context"; return false; }
    part.exits.clear();
    part.use = part.def = part.wrote = 0;
    return true;
}

// A call, a return, a jump to another function, a trap: everything that is newer in `own` goes to the context, but for the flags that nobody reads there.
void Reader::leave_with_context(const Step& s) {
    const bool dead = program_.config.flags_dead_at_calls && !function_.flags_cross_calls;
    const uint32_t at_calls = dead ? 0u : uint32_t(kStatusFlags);
    uint32_t visible = kStatusFlags;
    uint64_t kept = kept_by(program_.image.abi);
    if (s.flow == Flow::Return && dead) visible = function_.given_flags;
    if (s.flow == Flow::TailCall) visible = passed_on(s.target);
    if (s.flow == Flow::CallIndirect || (s.flow == Flow::TailIndirect && s.import)) visible = at_calls;
    if (s.flow == Flow::Call) {
        const Function* g = program_.function_at(s.target);
        const bool known = g && g->host_symbol.empty();
        visible = at_calls | (!known ? 0u : g->flags_cross_calls ? uint32_t(kStatusFlags) : g->call_flags);
        const uint64_t changed = known ? changes_.of(s.target) : CalleeChanges::kMode;
        kept &= ~changed;
        if (changed & CalleeChanges::kMode) kept &= kGeneral;
    } else {
        kept &= kGeneral;                    // a vector is only kept over a call that cannot change the rounding: the compiler does not know that it matters
    }
    part_->context = true;
    part_->store = kGeneral | kVectors | flags(visible | uint32_t(kDF));
    part_->lost = kEverything;
    part_->changes = kEverything & ~kept;
}

// Copies the text to Part::text with `own` where the context was, and collects what it does. What an instruction does to vector registers and to flags is asked
// of the decoder, for a helper's name does not say it; what it does to general registers is in the text.
bool Reader::scan(std::string_view text) {
    owners_.clear();
    conditional_ = 0;
    assigned_ = 0;
    in_exit_ = unknown_ = all_ = odd_ = false;
    std::string& out = part_->text;
    std::vector<bool> blocks;                // the open braces: whether it depends on something if they are run
    std::string_view word;
    bool owes_return = false;                // x64_call has been left behind: what follows must be the return
    char before = ';';
    for (size_t i = 0; i < text.size();) {
        const char ch = text[i];
        if (std::isspace(static_cast<unsigned char>(ch))) { out += ch; ++i; continue; }
        if (ch == '"') {
            size_t end = i + 1;
            while (end < text.size() && text[end] != '"') end += text[end] == '\\' ? 2 : 1;
            out += text.substr(i, end + 1 - i);
            i = end + 1;
            before = '"';
            continue;
        }
        if (is_word(ch)) {
            size_t end = i;
            while (end < text.size() && is_word(text[end])) ++end;
            word = text.substr(i, end - i);
            if (word == "c" && before != '.') {
                i = token(text, i, before);
                before = ']';
                continue;
            }
            if (owners_.empty()) {
                odd_ = odd_ || owes_return != (word == "return");
                const bool jumps = word == "goto", tail = word == "X64_TAIL";
                if (jumps || tail || word == "x64_call" || word == "x64_nonlocal") {
                    Exit e;
                    e.begin = out.size();
                    if (jumps) {
                        const char* digits = text.data() + end + 3;                             // " L_"
                        const auto read = std::from_chars(digits, text.data() + text.size(), e.target, 16);
                        if (read.ec != std::errc()) { why = "a goto to a name that is not an address"; return false; }
                    } else if (tail) {
                        const Step* s = piece_->step;
                        const uint64_t to = !s ? piece_->on : s->flow == Flow::Branch || s->flow == Flow::Jump ? s->target : kNone;
                        e.visible = kGeneral | kVectors | flags(passed_on(to) | uint32_t(kDF));
                    }
                    part_->exits.push_back(e);
                    in_exit_ = true;
                }
                owes_return = word == "x64_call";
            }
            for (const std::string_view name : kByAddress) unknown_ = unknown_ || word.starts_with(name);
            out += word;
            before = word.back();
            i = end;
            continue;
        }
        if (ch == '(') owners_.push_back(name_before(text, i));
        if (ch == ')' && !owners_.empty()) owners_.pop_back();
        if (ch == '{') {
            blocks.push_back(before == ')' || (word == "else" && before == 'e'));
            conditional_ += blocks.back();
        }
        if (ch == '}' && !blocks.empty()) { conditional_ -= blocks.back(); blocks.pop_back(); }
        out += ch;
        if (ch == ';' && owners_.empty()) {
            part_->def |= assigned_;
            assigned_ = 0;
            if (in_exit_) part_->exits.back().end = out.size();
            in_exit_ = false;
        }
        before = ch;
        ++i;
    }
    odd_ = odd_ || owes_return;
    return true;
}

// `c` at `i`: a register, a flag, something else of the context, or the context as an argument. Returns where the text goes on.
size_t Reader::token(std::string_view text, size_t i, char before) {
    std::string& out = part_->text;
    const std::string_view owner = owners_.empty() ? std::string_view() : owners_.back();
    if (i + 1 >= text.size() || text[i + 1] != '.') {
        if (in_exit_) { out += 'c'; return i + 1; }                       // it is written there first
        const Helper* helper = inlined(owner);
        out += helper ? "own" : "c";
        if (helper) {
            part_->use |= helper->touches & ~part_->def;
            part_->wrote |= helper->touches;
            if (owner == "x64_flags_word") part_->use |= kFlags;
        } else {
            unknown_ = true;
            all_ = all_ || !owner.starts_with("x64_") || std::find(std::begin(kChangeAll), std::end(kChangeAll), owner) != std::end(kChangeAll);
        }
        return i + 1;
    }
    size_t end = i + 2;
    while (end < text.size() && is_word(text[end])) ++end;
    const std::string_view member = text.substr(i + 2, end - i - 2);
    Set variable = 0;
    if (member == "r" || member == "v") {
        unsigned n = 0;
        std::from_chars(text.data() + end + 1, text.data() + text.size(), n);
        end = text.find(']', end) + 1;
        if (member == "v") vector_register(n & 15);
        else variable = bit(n & 15);
    } else {
        for (unsigned f = 0; f < std::size(kFlagNames); ++f) if (kFlagNames[f].name == member) variable = bit(kFlag + f);
        if (!variable) { out += text.substr(i, end - i); return end; }     // fs_base, mxcsr, fcw: only in the context
    }
    out += "own";
    out += text.substr(i + 1, end - i - 1);
    if (!variable) return end;

    const size_t next = std::min(text.find_first_not_of(' ', end), text.size());
    const char first = next < text.size() ? text[next] : ';', second = next + 1 < text.size() ? text[next + 1] : ';';
    const bool assigns = first == '=' && second != '=', modifies = second == '=' && std::string_view("+-^|&").find(first) != std::string_view::npos;
    const bool part_of_it = before == '(' && (owner == "x64_set8" || owner == "x64_set8h" || owner == "x64_set16");
    if (assigns || modifies || part_of_it) part_->wrote |= variable;
    if (assigns && conditional_ == 0 && (before == ';' || before == '{' || before == '}')) assigned_ |= variable;
    else part_->use |= variable & ~part_->def;
    return end;
}

// Legacy instructions leave the upper half of a register alone and VEX ones clear it; only some write all of the lower half.
void Reader::vector_register(unsigned n) {
    const uint64_t low = bit(kLow + n), both = low | bit(kHigh + n);
    bool known = false;
    for (unsigned i = 0; piece_->step && i < code_.info.operand_count; ++i) {
        const ZydisDecodedOperand& o = code_.operands[i];
        if (register_of(o) != low) continue;
        known = true;
        if (o.actions & ZYDIS_OPERAND_ACTION_MASK_READ) part_->use |= ZydisRegisterGetClass(o.reg.value) == ZYDIS_REGCLASS_YMM ? both : low;
        if (!(o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
        const LaneOp* lane = lane_op_of_legacy(code_.info.mnemonic);
        const bool scalar = code_.is(ZYDIS_MNEMONIC_MOVSS) || code_.is(ZYDIS_MNEMONIC_MOVSD);         // from memory they clear what they do not load
        const bool whole = is_vex(code_) || (lane && (lane->shape == LaneShape::Unary || lane->shape == LaneShape::UnaryImm)) || code_.is(ZYDIS_MNEMONIC_MOVD)
                           || code_.is(ZYDIS_MNEMONIC_MOVQ) || (scalar && code_.operands[1].type == ZYDIS_OPERAND_TYPE_MEMORY);
        const Set written = is_vex(code_) ? both : low;
        part_->wrote |= written;
        if (whole && i == 0 && o.actions == ZYDIS_OPERAND_ACTION_WRITE) part_->def |= written;
        else part_->use |= written;
    }
    if (known) return;
    part_->use |= both;
    part_->wrote |= both;
}

// ---------------------------------------------------------------------------------------------------- the copies

void solve(std::vector<Part>& parts) {
    for (bool changed = true; changed;) {
        changed = false;
        const auto reach = [&](size_t i, Set dirty) {
            if (i >= parts.size() || (dirty & ~parts[i].dirty) == 0) return;
            parts[i].dirty |= dirty;
            changed = true;
        };
        for (size_t i = 0; i < parts.size(); ++i) {
            const Set left = parts[i].left();
            if (parts[i].falls) reach(i + 1, left);
            for (const Exit& e : parts[i].exits) if (e.target != kNone) reach(size_t(e.target), left);
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = parts.size(); i-- != 0;) {
            Part& p = parts[i];
            Set after = p.falls && i + 1 < parts.size() ? parts[i + 1].need : 0;
            for (const Exit& e : p.exits) after |= e.target != kNone ? parts[size_t(e.target)].need : p.left() & e.visible;
            const Set need = p.context ? (after & ~p.changes) | (p.dirty & p.store) : p.use | (after & ~p.def);
            changed = changed || need != p.need;
            p.need = need;
        }
    }
}

// One line of assignments, or nothing.
std::string copies(Set s, const char* to, const char* from) {
    std::string out;
    const auto add = [&](const std::string& name) { out += to + name + " = " + from + name + "; "; };
    for (unsigned n = 0; n < 16; ++n) if (s & bit(n)) add(".r[" + std::to_string(n) + "]");
    for (unsigned n = 0; n < 16; ++n) {
        const std::string name = ".v[" + std::to_string(n) + "]";
        const bool low = (s & bit(kLow + n)) != 0, high = (s & bit(kHigh + n)) != 0;
        if (low && high) add(name);
        else if (low) out += "x64_movaps(" + (to + name) + ", " + from + name + "); ";
        else if (high) { add(name + ".q[2]"); add(name + ".q[3]"); }
    }
    for (unsigned f = 0; f < std::size(kFlagNames); ++f) if (s & bit(kFlag + f)) add("." + std::string(kFlagNames[f].name));
    return out;
}
std::string load(Set s) { return copies(s, "own", "c"); }
std::string store(Set s) { return copies(s, "c", "own"); }
void line(std::string& out, const std::string& s) {
    if (s.empty()) return;
    out += "    ";
    out.append(s, 0, s.size() - 1);
    out += '\n';
}

void write(const std::vector<Part>& parts, std::string& out) {
    out += "    X64Context own;\n";
    Set behind = kEverything;                // the context has it and `own` does not
    bool reached = true;
    for (const Part& p : parts) {
        if (!p.label.empty()) {
            if (reached) line(out, load(behind & p.need));
            out += p.label;
            behind = 0;                      // every way that comes here has brought what is needed
        } else if (!reached) {
            behind = kEverything;
        }
        out += p.comment;
        if (p.context) {
            line(out, store(p.dirty & p.store));
            out += p.original;
            behind |= p.changes;
        } else {
            line(out, load(behind & p.use));
            behind &= ~(p.use | p.def);
            size_t at = 0;
            for (const Exit& e : p.exits) {
                const std::string first = e.target != kNone ? load(behind & parts[size_t(e.target)].need) : store(p.left() & e.visible);
                out.append(p.text, at, e.begin - at);
                if (!first.empty()) out += "{ " + first;
                out.append(p.text, e.begin, e.end - e.begin);
                if (!first.empty()) out += " }";
                at = e.end;
            }
            out.append(p.text, at);
        }
        reached = p.falls;
    }
}

}  // namespace

bool in_locals(const Program& program, const Function& function, const CalleeChanges& changes, const std::vector<Piece>& pieces, std::string& out,
               std::string& why) {
    std::unordered_map<uint64_t, size_t> places;
    for (size_t i = 0; i < pieces.size(); ++i) if (pieces[i].step) places.emplace(pieces[i].step->rva, i);
    std::vector<Part> parts(pieces.size());
    Reader reader(program, function, changes);
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (!reader.read(pieces[i], parts[i])) { why = reader.why; return false; }
        for (Exit& e : parts[i].exits) {
            if (e.target == kNone) continue;
            const auto place = places.find(e.target);
            if (place == places.end()) { why = "a goto to somewhere else"; return false; }
            e.target = place->second;
        }
    }
    solve(parts);
    write(parts, out);
    return true;
}

}  // namespace nue::x64recomp
