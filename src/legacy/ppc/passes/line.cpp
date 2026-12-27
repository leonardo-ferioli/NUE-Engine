#include "passes/line.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::ppc::tool::passes {
namespace {
using Kind = Token::Kind;

bool in_word(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
template <size_t N> bool is_one_of(std::string_view s, const std::string_view (&list)[N]) { return std::find(std::begin(list), std::end(list), s) != std::end(list); }

// Fields of the context that stay there: nobody keeps them in a local.
constexpr std::string_view kFields[] = {"functions", "hooks", "host", "downcount", "attention", "fpscr", "msr", "pc", "target", "reserved", "reserved_address", "reserved_bytes",
    "vrsave", "vscr", "gqr", "hid2", "srr0", "srr1", "sprg", "pipe"};

bool name_register(std::string_view name, Token& t) {
    if (name == "xer" || name == "ctr" || name == "lr") { t.kind = name == "xer" ? Kind::Xer : name == "ctr" ? Kind::Ctr : Kind::Lr; return true; }
    size_t digits = 1;
    if (name.starts_with("cr")) { t.kind = Kind::Cr; digits = 2; }
    else if (name.starts_with('r')) t.kind = Kind::Gpr;
    else if (name.starts_with('f')) t.kind = Kind::Fpr;
    else if (name.starts_with('v')) t.kind = Kind::Vr;
    else return false;
    if (name.size() == digits || name.size() > digits + 2) return false;
    t.number = 0;
    for (const char c : name.substr(digits)) {
        if (c < '0' || c > '9') return false;
        t.number = t.number * 10 + uint32_t(c - '0');
    }
    return t.number < (t.kind == Kind::Cr ? 8u : 32u);
}

// The function whose parentheses `at` is in, "" when there are none: `f` in f<a>(b, (cast*)at.
std::string_view called(std::string_view s, size_t at, size_t* begins = nullptr) {
    int depth = 0;
    for (size_t p = at; p-- != 0;) {
        if (s[p] == ')') ++depth;
        else if (s[p] == '(' && depth-- == 0) {
            size_t end = p;
            if (end != 0 && s[end - 1] == '>')
                for (int angles = 0; end != 0;) {
                    --end;
                    if (s[end] == '>') ++angles;
                    else if (s[end] == '<' && --angles == 0) break;
                }
            size_t begin = end;
            while (begin != 0 && in_word(s[begin - 1])) --begin;
            if (begins) *begins = begin;
            return s.substr(begin, end - begin);
        }
    }
    return {};
}
bool starts_statement(std::string_view s, size_t at) {
    while (at != 0 && s[at - 1] == ' ') --at;
    return at == 0 || s[at - 1] == ';' || s[at - 1] == '{' || s[at - 1] == '}';
}
// Helpers whose register arguments are values or const references.
bool takes_values(std::string_view function) {
    static constexpr std::string_view kFunctions[] = {"compare", "ppc_negate", "ppc_single", "ppc_sqrt", "ppc_round"};
    return is_one_of(function, kFunctions) || function.starts_with("ppc_ps_") || function.starts_with("ppc_exact_") || function.starts_with("PPC_PSQ_") ||
        function.starts_with("ppc_v") || function.starts_with("PPC_GUEST_V");
}
}  // namespace

Token next_token(std::string_view s, size_t& from) {
    Token t;
    for (size_t p = s.find("ctx", from); p != std::string_view::npos; p = s.find("ctx", p + 3)) {
        if ((p != 0 && (in_word(s[p - 1]) || s[p - 1] == '.')) || (p + 3 < s.size() && in_word(s[p + 3]))) continue;
        t.at = p;
        t.end = t.after = from = p + 3;
        t.kind = Kind::Context;
        if (from >= s.size() || s[from] != '.') return t;
        size_t q = p + 4;
        while (q < s.size() && in_word(s[q])) ++q;
        const std::string_view name = s.substr(p + 4, q - p - 4);
        t.end = t.after = from = q;
        if (q + 1 < s.size() && s[q] == '.' && in_word(s[q + 1])) {
            size_t e = q + 1;
            while (e < s.size() && in_word(s[e])) ++e;
            t.field = s.substr(q + 1, e - q - 1);
            t.after = e;
        }
        if (!name_register(name, t)) t.kind = is_one_of(name, kFields) ? Kind::Field : Kind::Strange;
        return t;
    }
    return t;
}

std::string blanked(std::string_view line) {
    std::string s(line);
    bool string = false;
    for (size_t p = 0; p < s.size(); ++p) {
        if (string) {
            const bool escape = s[p] == '\\' && p + 1 < s.size();
            string = s[p] != '"';
            if (string) s[p] = ' ';
            if (escape) s[++p] = ' ';
        } else if (s[p] == '"') string = true;
        else if (s[p] == '/' && p + 1 < s.size() && s[p + 1] == '/') { std::fill(s.begin() + ptrdiff_t(p), s.end(), ' '); break; }
    }
    return s;
}

Regs Reader::bits(const Token& t, bool* whole) const {
    const std::string_view f = t.field;
    bool all = f.empty();
    Regs r;
    switch (t.kind) {
        case Kind::Gpr:
        case Kind::Ctr:
            r = one(t.kind == Kind::Ctr ? kCtr : kGpr + t.number);
            all = all || f == "u64" || f == "s64" || (!cpu_.mode64 && (f == "u32" || f == "s32"));         // what is above has no meaning on the 750 family
            break;
        case Kind::Fpr:
            if (!cpu_.paired) { r = one(kFpr + t.number); all = all || f == "f64" || f == "u64" || f == "s64"; }
            else if (all) r = one(kFpr + t.number) | one(kHalf + t.number);
            else if (f == "ps1" || f == "ps1_u64") { r = one(kHalf + t.number); all = true; }
            else { r = one(kFpr + t.number); all = f == "f64" || f == "u64" || f == "s64"; }
            break;
        case Kind::Vr: r = one(kVr + t.number); break;
        case Kind::Cr: r = one(kCr + t.number); all = all || f == "compare" || f == "set" || f == "setFromMask"; break;
        case Kind::Xer:
            if (f == "ca") { r = one(kXerCa); all = true; }
            else if (all || f == "set" || f == "get") { r = one(kXerSo) | one(kXerCa); all = f != "get"; }
            else r = one(kXerSo);
            break;
        case Kind::Lr: r = one(kLr); all = true; break;
        default: break;
    }
    if (whole) *whole = all;
    return r;
}

// `chained`: where the right side of an assignment begins that starts a statement, since `a = b = c` writes both.
void Reader::access(std::string_view s, const Token& t, bool conditional, size_t& chained, Line& line) const {
    bool whole = false;
    const Regs r = bits(t, &whole) & tracked_;
    const bool begins = t.at == chained || starts_statement(s, t.at);
    chained = std::string_view::npos;
    size_t past = t.after;
    if (past < s.size() && s[past] == '[') {
        whole = false;
        past = std::min(s.find(']', past), s.size() - 1) + 1;
    }
    const std::string_view before = s.substr(0, t.at), after = s.substr(past);
    line.named |= r;

    bool reads = true, writes = false;
    const auto writes_it = [&](bool nothing_stays) { writes = true; reads = !nothing_stays; };
    const auto compound = [&] {                                          // += and its like, ++, --
        if (after.size() > 3 && after[0] == ' ' && after[2] == '=' && std::string_view("+-*/%&|^").find(after[1]) != std::string_view::npos) return true;
        return after.starts_with(" <<= ") || after.starts_with(" >>= ") || after.starts_with("++") || after.starts_with("--") || before.ends_with("++") || before.ends_with("--");
    };
    const bool sure = begins && !conditional;
    if (t.kind == Kind::Cr || t.kind == Kind::Xer) {
        if (t.field == "compare" || t.field == "set" || t.field == "setFromMask") {
            line.def |= r;
            (sure ? line.kill : line.use) |= r;
            return;
        }
    }
    if (after.starts_with(" = ")) {
        if (begins) chained = past + 3;
        writes_it(whole && sure);
    } else if (compound()) writes_it(false);
    else if (before.ends_with('&') && !before.ends_with("&&")) writes_it(false);          // its address
    else if (t.kind == Kind::Vr && !t.field.empty() && past == t.after) {                                  // an array, which becomes a pointer
        size_t call = 0;
        const std::string_view function = called(s, t.at, &call);
        const bool target = s.substr(call, t.at - call).find(',') == std::string_view::npos;
        if (function.starts_with("simde_mm_store") && target) {
            const bool full = function == "simde_mm_store_si128" || function == "simde_mm_store_ps" || function == "simde_mm_store_pd";
            writes_it(full && !conditional && starts_statement(s, call));
        } else if (!function.starts_with("simde_mm_load")) writes_it(false);
    } else if (t.field.empty() && (before.ends_with('(') || before.ends_with(", "))) {                     // an argument
        const std::string_view function = called(s, t.at);
        if (t.kind == Kind::Xer && function == "compare") { line.use |= one(kXerSo) & tracked_; return; }
        if (!takes_values(function)) writes_it(false);
    }
    if (writes) line.def |= r;
    if (writes && !reads) line.kill |= r;
    if (reads) line.use |= r;
    // PPC_STORE_U32(ctx.r1.u32 + 8, ctx.r5.u32): what a variadic function does first, for registers that perhaps nobody filled.
    if (!writes && (abi_.arguments & r).any() && after == ");" && before.ends_with(", ") && s.starts_with("PPC_STORE_U") && s.find("(ctx.r1.u32 + ") == 13) line.home |= r;
}

void Reader::helper(std::string_view s, const Token& t, Line& line) const {
    const std::string_view function = called(s, t.at);
    static constexpr std::string_view kModes[] = {"ppc_write_fpscr", "ppc_set_fpscr_bit", "ppc_take_fpscr_field"};
    static constexpr std::string_view kHarmless[] = {"ppc_load", "ppc_store", "ppc_read_fpscr", "ppc_exact_", "ppc_last_single", "ppc_to_first", "ppc_zero_block", "ppc_pipe", "ppc_psq_"};
    if (!s.substr(0, t.at).ends_with('(')) line.strange = "ctx";
    else if (function == "ppc_store_conditional") {
        line.does = Does::Helper;
        line.needs = one(kXerSo) & tracked_;
        line.gives = one(kCr) & tracked_;
    } else if (is_one_of(function, kModes)) line.does = Does::Mode;
    else if (std::none_of(std::begin(kHarmless), std::end(kHarmless), [&](std::string_view h) { return function.starts_with(h); })) line.strange = std::string(function) + "(ctx)";
}

void Reader::macros(std::string_view s, bool conditional, Line& line) const {
    // Without a register of their own: the hooks behind them find none (README.md), and those with a register as an argument name it.
    static constexpr std::string_view kHarmless[] = {"PPC_LOAD_U", "PPC_STORE_U", "PPC_STACK_", "PPC_PIPE_U", "PPC_PSQ_", "PPC_ZERO_BLOCK", "PPC_GUEST_V", "PPC_SYNC", "PPC_LWSYNC", "PPC_EIEIO",
        "PPC_ISYNC", "PPC_MFTB", "PPC_MFSPR", "PPC_MTSPR", "PPC_MSR_CHANGED", "PPC_LOOP", "PPC_ENTER", "PPC_SLOW_ABOVE", "PPC_ORDERED", "PPC_LINKED_TARGET", "PPC_FUNC"};
    static constexpr struct { std::string_view name; Does does; bool leaves; } kLeaving[] = {
        {"PPC_CALL_FUNC", Does::Call, false}, {"PPC_CALL_INDIRECT_FUNC", Does::CallUnknown, false}, {"PPC_TAIL_CALL_FUNC", Does::Tail, true}, {"PPC_TAIL_CALL_INDIRECT_FUNC", Does::TailUnknown, true},
        {"PPC_SYSCALL", Does::Syscall, false}, {"PPC_TRAP", Does::Trap, false}, {"PPC_STOP", Does::Stop, true}};
    for (size_t p = s.find("PPC_"); p != std::string_view::npos; p = s.find("PPC_", p + 4)) {
        if (p != 0 && in_word(s[p - 1])) continue;
        size_t end = p;
        while (end < s.size() && in_word(s[end])) ++end;
        const std::string_view name = s.substr(p, end - p);
        if (std::any_of(std::begin(kHarmless), std::end(kHarmless), [&](std::string_view h) { return name.starts_with(h); })) continue;
        const auto leaving = std::find_if(std::begin(kLeaving), std::end(kLeaving), [&](const auto& l) { return l.name == name; });
        if (leaving == std::end(kLeaving)) {
            line.strange = std::string(name);
            // longjmp(r3, r4) and the call of setjmp(r3) read their arguments in the context, and do not say so.
            if (name == "PPC_RESUME" || name == "PPC_SAVE_CALL") line.named |= (one(kGpr + 3) | one(kGpr + 4)) & tracked_;
            continue;
        }
        line.does = leaving->does;
        if (leaving->does == Does::Call || leaving->does == Does::Tail) {
            const size_t close = s.find(')', end);
            if (close != std::string_view::npos && end < s.size() && s[end] == '(') line.callee = s.substr(end + 1, close - end - 1);
        }
        const bool alone = p == 0 || (leaving->does == Does::Stop && s.starts_with("default: ")) || (leaving->does == Does::Trap && s.starts_with("if ("));
        if (!alone) line.strange = std::string(name) + " inside a statement";
        if (leaving->leaves && !conditional) line.leaves = true;
    }
}

Line Reader::read(std::string_view s, bool maybe) const {
    Line line;
    const bool conditional = maybe || s.starts_with("if (") || s.starts_with("for (") || s.starts_with("while (");
    size_t from = 0, chained = std::string_view::npos;
    int fields = 0;                                                     // of CR that `mfcr` reads
    for (Token t = next_token(s, from); t.kind != Kind::None; t = next_token(s, from)) {
        if (t.is_register()) access(s, t, conditional, chained, line);
        else if (t.kind == Kind::Context) helper(s, t, line);
        else if (t.kind == Kind::Strange) line.strange = std::string(s.substr(t.at, t.end - t.at));
        fields += t.kind == Kind::Cr && t.field == "get";
        if (t.kind == Kind::Field && t.field.find("FlushMode") != std::string_view::npos) line.does = Does::Unit;
    }
    if (s.starts_with("ppc_vectorFlushMode(")) line.does = Does::Unit;
    macros(s, conditional, line);
    // The whole condition register in one number: what others left in the fields that no function gives back is nothing that a program can want.
    if (fields == 8) line.use = line.use - (range(kCr, kCr + 7) - abi_.kept);

    if (s.starts_with("return;")) { line.does = Does::Return; line.leaves = !conditional; }
    else if (s.find("return;") != std::string_view::npos) line.strange = "return inside a statement";
    if (s.starts_with("loc_") && s.ends_with(':')) line.label = s.substr(0, s.size() - 1);
    if (const size_t at = s.find("goto "); at != std::string_view::npos) {
        line.jump = s.substr(at + 5, s.find(';', at) - at - 5);
        if (at == 0) line.leaves = true;
    }
    return line;
}

}  // namespace nue::legacy::ppc::tool::passes
