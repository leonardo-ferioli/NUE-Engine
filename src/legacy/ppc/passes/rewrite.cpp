#include "passes/rewrite.hpp"
#include "passes/kept.hpp"

#include <algorithm>

#include <fmt/format.h>

namespace nue::legacy::ppc::tool::passes {
namespace {
using Kind = Token::Kind;

// r3.u32 becomes uint32_t(r3.u64). The two mean the same, but a union that is also read by its lower half makes clang keep the halves as two variables: the copy into the
// context is then two stores, and the function that was called reads all 64 bits at once and waits until both have reached the cache.
std::string_view part_type(std::string_view field) {
    static constexpr struct { std::string_view field, type; } kParts[] = {{"u32", "uint32_t"}, {"s32", "int32_t"}, {"u16", "uint16_t"}, {"s16", "int16_t"}, {"u8", "uint8_t"}, {"s8", "int8_t"}};
    for (const auto& p : kParts) if (p.field == field) return p.type;
    return {};
}
bool is_written(std::string_view before, std::string_view after) {
    const bool assigned = after.size() > 2 && after[0] == ' ' && (after.substr(1, 2) == "= " || (after[2] == '=' && std::string_view("+-*/%&|^").find(after[1]) != std::string_view::npos));
    return assigned || after.starts_with(" <<= ") || after.starts_with(" >>= ") || after.starts_with("++") || after.starts_with("--") || before.ends_with("++") || before.ends_with("--") ||
        (before.ends_with('&') && !before.ends_with("&&"));
}

// Whether an address begins at `at` that is r1 and a constant: "ctx.r1.u32)", "ctx.r1.u32 + 8,".
bool in_frame(std::string_view s, size_t at) {
    constexpr std::string_view kBase = "ctx.r1.u32";
    if (at > s.size() || !s.substr(at).starts_with(kBase)) return false;
    s = s.substr(at + kBase.size());
    if (s.starts_with(" + ")) s = s.substr(3);
    else return s.starts_with(')') || s.starts_with(',');
    if (s.starts_with('-')) s = s.substr(1);
    size_t digits = 0;
    while (digits < s.size() && s[digits] >= '0' && s[digits] <= '9') ++digits;
    return digits != 0 && digits < s.size() && (s[digits] == ')' || s[digits] == ',');
}
// PPC_LOAD_U32(ctx.r1.u32 + 8) -> PPC_STACK_LOAD_U32(...): nobody else knows the address, so the C++ compiler may join and drop these.
void own_frame(std::string& s) {
    for (const std::string_view access : {std::string_view("PPC_LOAD_U"), std::string_view("PPC_STORE_U")})
        for (size_t p = s.find(access); p != std::string::npos; p = s.find(access, p + access.size() + 6)) {
            const size_t bracket = s.find('(', p);
            if (bracket != std::string::npos && in_frame(s, bracket + 1)) s.insert(p + 4, "STACK_");
        }
}

// A load from the frame into registers and nothing else.
bool only_loads_frame(std::string_view s) {
    const size_t load = s.find("PPC_LOAD_U");
    if (!s.starts_with("ctx.") || load == std::string_view::npos || s.find(';') != s.size() - 1 || s.find("PPC_", load + 1) != std::string_view::npos) return false;
    const size_t helper = s.find("ppc_");
    if (helper != std::string_view::npos && !s.substr(helper).starts_with("ppc_from_single(PPC_LOAD_U")) return false;
    const size_t bracket = s.find('(', load);
    return bracket != std::string_view::npos && in_frame(s, bracket + 1);
}

// To the compiler an operation on floating-point numbers has nothing to do with the rounding mode of the host. What a function reads after the mode has changed has to
// be computed before, and what it computes afterwards must not begin before: so both sides of the change take the numbers out of the compiler's sight.
std::string held(const Profile& cpu, const Regs& set) {
    std::string text;
    variables(cpu, set, [&](const char*, const std::string& name, const Regs&) { text += fmt::format("__asm__ __volatile__(\"\" : \"+m\"({})); ", name); });
    return text;
}
std::string_view statement(std::string_view s) {
    s = stripped(s);
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.remove_suffix(1);
    return s;
}
}  // namespace

std::string Rewriter::line(const Job& job, std::string_view text) const {
    const std::string clean = blanked(text);
    const std::string_view s = clean;
    std::string out;
    size_t from = 0, copied = 0;
    for (Token t = next_token(s, from); t.kind != Kind::None; t = next_token(s, from)) {
        if (!t.is_register() || !(reader.bits(t) & flow.local).any()) continue;
        out += text.substr(copied, t.at - copied);
        const std::string_view name = text.substr(t.at + 4, t.end - t.at - 4), after = s.substr(t.after);
        const std::string_view type = t.kind == Kind::Gpr || t.kind == Kind::Ctr ? part_type(t.field) : std::string_view();
        if (!type.empty() && !is_written(s.substr(0, t.at), after)) {
            out += fmt::format("{}({}.u64)", type, name);
            copied = t.after;
        } else {
            out += name;
            copied = t.end;
        }
    }
    out += text.substr(copied);
    if (job.frame) own_frame(out);
    return out;
}

// Lines between two places where others see the registers. What only a return would have needed goes: the restore of a register that nobody reads, LR.
void Rewriter::run(Job& job, const Node& n) const {
    std::vector<bool> dead(n.last - n.first, false);
    Regs live = live_after(n);
    for (uint32_t k = n.last; k-- != n.first;) {
        const std::string clean = blanked(job.b.line(k));
        const std::string_view s = statement(clean);
        const Line l = reader.read(s);
        const bool link = flow.link && l.def == one(kLr) && s.starts_with("ctx.lr = ") && s.find(';') == s.size() - 1;
        const bool load = l.def.any() && l.def == l.kill && flow.local.holds(l.def) && only_loads_frame(s);
        if ((link || load) && !(live & l.def).any()) { dead[k - n.first] = true; continue; }
        live = (live - l.kill) | l.use;
    }
    for (uint32_t k = n.first; k < n.last; ++k) if (!dead[k - n.first]) job.out += line(job, job.b.line(k));
}

void Rewriter::leaving(Job& job, const Node& n) const {
    const Profile& cpu = *unit.cpu;
    const Copies c = copies_at(bodies, flow, job.b, n);
    const Body* const g = n.callee >= 0 ? &bodies[size_t(n.callee)] : nullptr;
    const bool mode = n.does == Does::Mode || (n.does == Does::Call && g->changes_mode);
    if (n.does == Does::Unit) return unit_turns(job, n);
    const std::string hold = mode ? held(cpu, live_after(n) & (job.b.named | c.lent) & flow.local & kFloats) : std::string();
    const auto put = [&](const std::string& statements) { if (!statements.empty()) job.out += "\t" + statements + "\n"; };
    std::string text = line(job, job.b.line(n.first));

    if (n.does == Does::Trap && c.out.any() && stripped(text).starts_with("if (")) {
        const size_t trap = text.find("PPC_TRAP(");
        const size_t end = text.find_last_of(';');
        if (trap != std::string::npos && end != std::string::npos && end > trap) {
            text.insert(end + 1, " }");
            text.insert(trap, "{ " + copies(cpu, c.out, "ctx.", ""));
        }
        job.out += text;
        return;
    }
    put(copies(cpu, c.out, "ctx.", ""));
    put(hold);
    if (c.lent.any()) {
        std::string keep = "{ ";
        variables(cpu, c.lent, [&](const char* type, const std::string& name, const Regs&) { keep += fmt::format("const {0} his_{1} = ctx.{1}; ", type, name); });
        put(keep + copies(cpu, c.lent, "ctx.", ""));
    }
    job.out += text;
    if (c.lent.any()) put(copies(cpu, c.lent & g->clobbers, "", "ctx.") + copies(cpu, c.lent, "ctx.", "his_") + "}");
    put(copies(cpu, c.in, "", "ctx."));
    put(hold);
}

// The numbers are held only where the host really changes, which is seldom: these lines stand in every loop. The condition is that of the functions that are called.
void Rewriter::unit_turns(Job& job, const Node& n) const {
    const std::string text = line(job, job.b.line(n.first)), hold = held(*unit.cpu, live_after(n) & job.b.named & flow.local & kFloats);
    if (hold.empty()) { job.out += text; return; }
    const std::string_view s = stripped(text);
    if (s.find("Unconditional") != std::string_view::npos) { job.out += "\t" + hold + "\n" + text + "\t" + hold + "\n"; return; }
    const bool scalar = s.starts_with("ctx.fpscr.disableFlushMode");
    job.out += scalar ? "\t{ const bool turns = (ctx.fpscr.csr & PPCFPSCRRegister::kFlushMask) != 0;\n"
                      : "\t{ const bool turns = (ctx.fpscr.csr & (PPCFPSCRRegister::kFlushMask | PPCFPSCRRegister::kRoundMask)) != PPCFPSCRRegister::kFlushMask || !(ctx.vscr & 0x10000u);\n";
    job.out += "\tif (turns) [[unlikely]] { " + hold + "}\n" + text + "\tif (turns) [[unlikely]] { " + hold + "} }\n";
}

std::string Rewriter::function(const Body& b) const {
    Job job{b, unit.options.volatile_as_local && private_frame(unit, *b.function), {}};
    job.out.reserve(b.text->size() + b.text->size() / 4);
    Regs locals = b.named;
    for (const Node& n : b.nodes) if (n.does == Does::Call) locals |= copies_at(bodies, flow, b, n).lent;
    locals = locals & flow.local;
    uint32_t next = 0;
    for (const Node& n : b.nodes) {
        for (; next < n.first; ++next) job.out += b.line(next);         // comments, which belong to no node
        next = n.last;
        if (n.first == 0) {
            job.out += b.line(0);
            job.out += declarations(*unit.cpu, locals, b.hard_in | b.soft_in);
        } else if (n.does == Does::Nothing) run(job, n);
        else leaving(job, n);
    }
    job.out += std::string_view(*b.text).substr(b.lines[next]);         // the empty line after the function
    return std::move(job.out);
}

}  // namespace nue::legacy::ppc::tool::passes
