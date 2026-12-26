// volatile_as_local: the volatile registers (r0, r3-r12, f0-f13, v0-v13, v32-v63) become locals of
// each recompiled function, and ctx only carries them where another function can see them.
//
// Without it every call and return stores all the scratch registers the function has touched, because
// the compiler can't know that the callee doesn't read them. This pass knows: it works on the emitted
// C++ of the whole program, finds which registers each function reads before writing them and which
// ones its callers read afterwards, and writes only those copies.
//
// Exact, from the code itself:
//   - direct calls: what the callee reads (reads), what it may write (writes), and what its callers
//     read after the call (results, joined over all the call sites; those of the indirect call sites go
//     to every function). A register the callee doesn't write stays in its local across the call.
// Assumed, from the calling convention:
//   - unknown callees (indirect calls, imports, the port's host_functions) read r3-r10, f1-f13 and
//     v1-v13, and nothing they receive is a leftover of an earlier call other than r3, r4, f1-f4, v1-v4.
//   - host code that calls a recompiled function reads only those results.
// "hard" registers below come from an instruction that reads them; "soft" ones from those assumptions.
//
// r1 is a local too. A function that leaves r1 as it found it (checked) needs no reload after the call.
//
// The return address goes straight to the word below the caller's r1, where every function that makes
// calls would save it, instead of to ctx.lr for the callee to copy there. Guest stack walks keep
// working; ctx.lr is no longer kept up to date.
//
// Saves of non-volatile registers at the start of a function are left out: under non_volatile_as_local
// the local holds nothing yet.
//
// Functions that call setjmp, or that have a mid-asm hook, keep everything in ctx ("raw").
#include "pch.h"
#include "recompiler.h"
#include <array>
#include <bit>
#include <set>
#include <string_view>

namespace
{
    struct Regs
    {
        uint64_t lo = 0, hi = 0;    // lo: r0-r31, f0-f31; hi: v0-v13, then v32-v63 from bit 14
        bool any() const { return (lo | hi) != 0; }
        bool operator==(const Regs& o) const { return lo == o.lo && hi == o.hi; }
        Regs operator|(const Regs& o) const { return { lo | o.lo, hi | o.hi }; }
        Regs operator&(const Regs& o) const { return { lo & o.lo, hi & o.hi }; }
        Regs operator-(const Regs& o) const { return { lo & ~o.lo, hi & ~o.hi }; }
        Regs& operator|=(const Regs& o) { lo |= o.lo; hi |= o.hi; return *this; }
        size_t count() const { return size_t(std::popcount(lo) + std::popcount(hi)); }
    };

    constexpr Regs Range(char kind, int first, int last)
    {
        Regs s;
        for (int n = first; n <= last; ++n)
        {
            if (kind == 'r') s.lo |= 1ull << n;
            else if (kind == 'f') s.lo |= 1ull << (32 + n);
            else s.hi |= 1ull << (n < 14 ? n : n - 32 + 14);
        }
        return s;
    }

    constexpr Regs Join(std::initializer_list<Regs> sets)
    {
        Regs s;
        for (const Regs& x : sets) { s.lo |= x.lo; s.hi |= x.hi; }
        return s;
    }

    constexpr Regs kAll = Join({ Range('r', 0, 0), Range('r', 3, 12), Range('f', 0, 13), Range('v', 0, 13), Range('v', 32, 63) });
    constexpr Regs kStack = Range('r', 1, 1);
    constexpr Regs kHostArguments = Join({ Range('r', 3, 10), Range('f', 1, 13) });
    constexpr Regs kArguments = Join({ kHostArguments, Range('v', 1, 13) });
    constexpr Regs kResults = Join({ Range('r', 3, 4), Range('f', 1, 4), Range('v', 1, 4) });

    template<typename F>
    void ForEach(const Regs& s, F&& fn)
    {
        for (int i = 0; i < 64; ++i)
            if (s.lo >> i & 1) fn(i < 32 ? 'r' : 'f', i & 31);
        for (int i = 0; i < 64; ++i)
            if (s.hi >> i & 1) fn('v', i < 14 ? i : i - 14 + 32);
    }

    enum class Callee : uint8_t { None, Direct, Hooked, Host, Indirect };

    struct Line
    {
        uint32_t begin = 0, end = 0;    // in the function's text, without the line feed
        Regs softUse;                   // an argument stored in its home slot (functions with "..."): it may never have been passed
        Regs use, def, kill;            // read; written (def includes partial writes); written whole
        Callee callee = Callee::None;
        int32_t target = -1;            // index of the called function
        bool next = true;               // control can reach the following line
        bool returns = false;
        bool drop = false;              // does nothing
        bool link = false;              // ctx.lr = the return address of the call that follows
        std::vector<uint32_t> to;       // other successors
        Regs hardOut, softOut, dirty;   // live after the line; possibly newer in the local before the line
    };

    struct Body
    {
        std::vector<Line> lines;
        Regs mentioned, written;        // by its own instructions
        Regs writes;                    // written, or by a callee
        Regs hardIn, softIn, results;
        Regs ownIn;                     // read by its own instructions before any call
        bool raw = false;
        bool blrl = false;              // calls through ctx.lr
        bool movesStack = false;        // can return with another r1
    };

    bool IsWord(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

    // Calls fn(position of "ctx.", kind, number, end) for every volatile register the line names.
    template<typename F>
    void ForEachToken(std::string_view s, F&& fn)
    {
        for (size_t p = s.find("ctx."); p != std::string_view::npos; p = s.find("ctx.", p + 4))
        {
            if (p != 0 && IsWord(s[p - 1]))
                continue;
            size_t q = p + 4;
            if (q >= s.size() || (s[q] != 'r' && s[q] != 'f' && s[q] != 'v'))
                continue;
            const char kind = s[q++];
            const size_t digits = q;
            int n = 0;
            while (q < s.size() && s[q] >= '0' && s[q] <= '9')
                n = n * 10 + (s[q++] - '0');
            if (q == digits || (q < s.size() && IsWord(s[q])))
                continue;
            const bool isVolatile = kind == 'v' ? (n < 14 || (n >= 32 && n < 64)) : kind == 'f' ? n < 14 : n < 2 || (n >= 3 && n < 13);
            if (isVolatile)
                fn(p, kind, n, q);
        }
    }

    // False if the line does something to a register this pass doesn't understand.
    bool Scan(std::string_view s, Line& line)
    {
        // mr r8,r8: a hint, not a read.
        if (const size_t equals = s.find(" = "); s.starts_with("ctx.") && equals != std::string_view::npos && s.ends_with(";") &&
            s.substr(0, equals) == s.substr(equals + 3, s.size() - equals - 4))
        {
            line.drop = true;
            return true;
        }

        bool ok = true;
        const bool conditional = s.starts_with("if ") || s.starts_with("for ");
        ForEachToken(s, [&](size_t p, char kind, int n, size_t q)
            {
                const Regs reg = Range(kind, n, n);
                const std::string_view before = s.substr(0, p);
                if (before.ends_with("&") && !before.ends_with("&&") && !before.ends_with("load_sd(&"))
                    ok = false;     // its address

                size_t e = q;       // past .field and [index]
                std::string_view field;
                if (e < s.size() && s[e] == '.')
                {
                    const size_t f = ++e;
                    while (e < s.size() && IsWord(s[e])) ++e;
                    field = s.substr(f, e - f);
                }
                bool whole = field.empty() || (kind != 'v' && (field == "u64" || field == "s64" || field == "f64"));
                // divw and divwu leave the upper half undefined.
                if (kind == 'r' && (field == "s32" || field == "u32") && s.find(" / ", e) != std::string_view::npos)
                    whole = true;
                if (e < s.size() && s[e] == '[')
                {
                    whole = false;
                    e = s.find(']', e);
                    if (e == std::string_view::npos) { ok = false; return; }
                    ++e;
                }

                bool writes = false, reads = true;
                const std::string_view after = s.substr(e);
                if (after.starts_with(" = "))
                {
                    writes = true;
                    reads = !(whole && p == 0 && !conditional);
                }
                else if (after.size() > 3 && after[0] == ' ' && IsWord(after[1]) == false && (after[2] == '=' || after.starts_with(" <<= ") || after.starts_with(" >>= ")) &&
                    after[1] != '=' && after[1] != '!' && after[1] != '<' && after[1] != '>')
                    writes = true;
                else if (after.starts_with(" <<= ") || after.starts_with(" >>= ") || after.starts_with("++") || after.starts_with("--") || before.ends_with("++") || before.ends_with("--"))
                    writes = true;
                else
                {
                    // simde_mm_store_ps(ctx.v0.f, ...), simde_mm_store_si128((simde__m128i*)ctx.v0.u8, ...)
                    std::string_view b = before;
                    if (b.ends_with("*)"))
                        b = b.substr(0, b.rfind('('));
                    if (b.ends_with("("))
                    {
                        size_t w = b.size() - 1;
                        while (w != 0 && IsWord(b[w - 1])) --w;
                        const std::string_view name = b.substr(w, b.size() - 1 - w);
                        if (name.starts_with("simde_mm_store"))
                        {
                            writes = true;
                            const bool full = name == "simde_mm_store_ps" || name == "simde_mm_store_si128" || name == "simde_mm_store_pd";
                            reads = !(full && w == 0);
                        }
                        else if (name == "memcpy" || name == "memset" || name == "memmove")
                            writes = true;
                    }
                }
                const bool home = kind == 'r' && n >= 3 && n <= 10 && s.starts_with("PPC_STORE_U64(ctx.r1.u32 + ") && s[27] != '-' && before.ends_with(", ");
                if (reads) (home ? line.softUse : line.use) |= reg;
                if (writes) line.def |= reg;
                if (writes && !reads) line.kill |= reg;
            });
        // Written and read in the same line (ctx.r3.u64 = ctx.r3.u64 + 1): the read comes first.
        return ok;
    }
}

bool Recompiler::VolatileRegistersToLocals(std::vector<std::string>& texts)
{
    std::unordered_map<std::string_view, int32_t> byName;
    std::vector<std::string_view> names(functions.size());
    for (size_t i = 0; i < functions.size(); ++i)
    {
        auto symbol = image.symbols.find(functions[i].base);
        if (symbol == image.symbols.end() || symbol->address != functions[i].base)
            continue;
        names[i] = symbol->name;
        byName.emplace(symbol->name, int32_t(i));
    }

    std::vector<Body> bodies(functions.size());
    size_t notUnderstood = 0;

    auto parse = [&](size_t index)
        {
            Body& body = bodies[index];
            const std::string_view text = texts[index];
            for (uint32_t a = 0; a < functions[index].size && !body.raw; a += 4)
                body.raw = config.midAsmHooks.count(uint32_t(functions[index].base + a)) != 0;
            if (text.find("setjmp(") != std::string_view::npos)
                body.raw = true;

            std::unordered_map<std::string_view, uint32_t> labels;
            struct Open { uint32_t line; char kind; std::vector<uint32_t> cases; };
            std::vector<Open> open;
            std::vector<std::pair<uint32_t, std::string_view>> gotos;
            bool afterFor = false;

            for (size_t p = 0; p < text.size(); )
            {
                size_t e = text.find('\n', p);
                if (e == std::string_view::npos) e = text.size();
                const uint32_t at = uint32_t(body.lines.size());
                Line& line = body.lines.emplace_back();
                line.begin = uint32_t(p);
                line.end = uint32_t(e);
                std::string_view s = text.substr(p, e - p);
                p = e + 1;
                while (!s.empty() && (s[0] == '\t' || s[0] == ' ')) s.remove_prefix(1);
                if (s.starts_with("//") || s.empty())
                    continue;
                if (size_t c = s.find(" // "); c != std::string_view::npos)
                    s = s.substr(0, c);

                if (afterFor)
                {
                    line.to.push_back(at - 1);
                    afterFor = false;
                }
                if (!Scan(s, line))
                {
                    body.raw = true;
                    ++notUnderstood;
                }
                if (s.starts_with("ctx.lr = 0x"))
                    line.link = true;
                if (s.find("target = ctx.lr") != std::string_view::npos)
                    body.blrl = true;
                body.written |= line.def;

                if (s.ends_with(":") && s.starts_with("loc_"))
                    labels.emplace(s.substr(0, s.size() - 1), at);
                if (s.starts_with("case ") || s == "default:")
                {
                    for (size_t k = open.size(); k-- != 0; )
                        if (open[k].kind == 's') { open[k].cases.push_back(at); break; }
                }
                if (s.starts_with("PPC_SWITCH_MISS("))
                    line.next = false;      // never comes back
                if (s.starts_with("for "))
                {
                    line.to.push_back(at + 2);
                    afterFor = true;
                }

                const size_t jump = s.find("goto ");
                if (jump != std::string_view::npos)
                {
                    const size_t semicolon = s.find(';', jump);
                    gotos.push_back({ at, s.substr(jump + 5, semicolon - jump - 5) });
                    if (jump == 0) line.next = false;
                }
                const size_t back = s.find("return;");
                if (back != std::string_view::npos)
                {
                    line.returns = true;
                    if (back == 0) line.next = false;
                }

                if (s.find("PPC_CALL_INDIRECT_FUNC(") != std::string_view::npos)
                {
                    line.callee = Callee::Indirect;
                    if (!s.starts_with("PPC_CALL_INDIRECT_FUNC(")) body.raw = true;
                }
                else if (s.ends_with("(ctx, base);"))
                {
                    std::string_view name = s.substr(0, s.size() - 12);
                    const bool strong = name.starts_with("__imp__");
                    auto it = byName.find(name);
                    if (it == byName.end() && strong)
                        it = byName.find(name.substr(7));
                    if (it == byName.end())
                        line.callee = Callee::Host;
                    else
                    {
                        line.target = it->second;
                        line.callee = CalledName(functions[size_t(it->second)].base, std::string(names[size_t(it->second)])) == name ? Callee::Direct : Callee::Hooked;
                        if (config.hostFunctions.count(uint32_t(functions[size_t(it->second)].base)))
                            line.callee = Callee::Hooked;
                    }
                    if (!std::all_of(name.begin(), name.end(), IsWord)) body.raw = true;
                }
                if (line.callee != Callee::None)
                    line.use |= kStack;
                body.mentioned |= line.use | line.softUse | line.def;

                for (char c : s)
                {
                    if (c == '{')
                        open.push_back({ at, s.starts_with("if ") ? 'i' : s.starts_with("switch ") ? 's' : ' ', {} });
                    else if (c == '}' && !open.empty())
                    {
                        Open& o = open.back();
                        if (o.kind == 'i') body.lines[o.line].to.push_back(at);
                        if (o.kind == 's')
                        {
                            body.lines[o.line].next = false;
                            for (uint32_t k : o.cases) body.lines[o.line].to.push_back(k);
                        }
                        open.pop_back();
                    }
                }
            }
            // A vector written element by element in consecutive lines is written whole.
            auto element = [&](size_t k, char& kind, int& n, size_t& width, size_t& index, size_t& mentions)
                {
                    if (k >= body.lines.size()) return false;
                    std::string_view s = text.substr(body.lines[k].begin, body.lines[k].end - body.lines[k].begin);
                    while (!s.empty() && s[0] == '\t') s.remove_prefix(1);
                    if (!s.starts_with("ctx.v")) return false;
                    size_t p0 = 1, q0 = 0;
                    ForEachToken(s, [&](size_t p, char c, int number, size_t q) { if (p == 0) { p0 = 0; q0 = q; kind = c; n = number; } });
                    if (p0 != 0) return false;
                    const std::string_view rest = s.substr(q0);
                    const size_t open = rest.find('['), close = rest.find("] = ");
                    if (open == std::string_view::npos || close == std::string_view::npos || close < open || open < 3) return false;
                    const std::string_view bits = rest.substr(2, open - 2);
                    width = bits == "8" ? 1 : bits == "16" ? 2 : bits == "32" ? 4 : bits == "64" ? 8 : 0;
                    if (width == 0) return false;
                    const auto parsed = std::from_chars(rest.data() + open + 1, rest.data() + close, index);
                    if (parsed.ec != std::errc() || parsed.ptr != rest.data() + close) return false;
                    mentions = 0;
                    ForEachToken(s, [&](size_t, char c, int number, size_t) { mentions += c == kind && number == n; });
                    return true;
                };
            for (size_t k = 0; k < body.lines.size(); ++k)
            {
                char kind = 0; int n = 0; size_t width = 0, index = 0, mentions = 0;
                if (!element(k, kind, n, width, index, mentions)) continue;
                const bool readsFirst = mentions > 1;
                uint32_t seen = 1u << index;
                bool readsLater = false;
                size_t last = k + 1;
                for (; ; ++last)
                {
                    char kind2 = 0; int n2 = 0; size_t width2 = 0, index2 = 0, mentions2 = 0;
                    if (!element(last, kind2, n2, width2, index2, mentions2) || n2 != n || width2 != width || index2 >= 16 / width || (seen >> index2 & 1)) break;
                    seen |= 1u << index2;
                    readsLater |= mentions2 > 1;
                }
                if (index < 16 / width && seen == (1u << (16 / width)) - 1 && (readsFirst || !readsLater))
                {
                    const Regs reg = Range(kind, n, n);
                    body.lines[k].kill |= reg;
                    if (!readsFirst) body.lines[k].use = body.lines[k].use - reg;
                }
                k = last - 1;
            }

            for (auto& [at, label] : gotos)
            {
                auto it = labels.find(label);
                if (it != labels.end()) body.lines[at].to.push_back(it->second);
                else body.raw = true;
            }
            // Running off the end is a return: the closing brace of the function (a wrapper can follow it).
            for (size_t k = 0; k < body.lines.size(); ++k)
                if (text.substr(body.lines[k].begin, body.lines[k].end - body.lines[k].begin) == "}")
                {
                    body.lines[k].returns = true;
                    body.lines[k].next = false;
                    break;
                }
        };
    for (size_t i = 0; i < functions.size(); ++i)
        parse(i);

    // Which functions can return with another r1 than they got: follow the constants added to it, also
    // through frame pointers (addi r31,r1,N ... addi r1,r31,-N).
    auto movesStack = [&](size_t index)
        {
            const Body& body = bodies[index];
            const std::string_view text = texts[index];
            constexpr int64_t kUnknown = INT64_MIN;
            using State = std::array<int64_t, 33>;      // r0-r31 and ea, from the r1 of the caller
            auto reg = [](std::string_view& s) -> int   // ctx.r1 or r31, then .field
                {
                    std::string_view t = s;
                    if (t.starts_with("ctx.")) t.remove_prefix(4);
                    if (t.empty() || t[0] != 'r') return -1;
                    int n = 0;
                    const auto parsed = std::from_chars(t.data() + 1, t.data() + t.size(), n);
                    if (parsed.ec != std::errc() || parsed.ptr == t.data() + t.size() || *parsed.ptr != '.' || n > 31) return -1;
                    t.remove_prefix(size_t(parsed.ptr - t.data()) + 1);
                    while (!t.empty() && IsWord(t[0])) t.remove_prefix(1);
                    s = t;
                    return n;
                };
            auto number = [](std::string_view s, int64_t& n)
                {
                    const auto parsed = std::from_chars(s.data(), s.data() + s.size(), n);
                    return parsed.ec == std::errc() ? parsed.ptr : nullptr;
                };
            std::vector<State> in(body.lines.size());
            std::vector<bool> reached(body.lines.size(), false);
            std::vector<uint32_t> work{ 0 };
            if (in.empty()) return false;
            in[0].fill(kUnknown);
            in[0][1] = 0;
            reached[0] = true;
            while (!work.empty())
            {
                const uint32_t k = work.back();
                work.pop_back();
                const Line& line = body.lines[k];
                State state = in[k];
                std::string_view s = text.substr(line.begin, line.end - line.begin);
                while (!s.empty() && s[0] == '\t') s.remove_prefix(1);
                if (line.returns && state[1] != 0)
                    return true;
                if (line.callee != Callee::None)
                {
                    if (line.callee == Callee::Direct && bodies[size_t(line.target)].movesStack) state[1] = kUnknown;
                    for (int n : { 0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 32 }) state[size_t(n)] = kUnknown;
                }
                else if (s.starts_with("ea = "))
                {
                    int64_t n = 0;
                    std::string_view t = s.substr(5);
                    const char* end = number(t, n);
                    state[32] = kUnknown;
                    if (end != nullptr)
                    {
                        t.remove_prefix(size_t(end - t.data()));
                        if (t.starts_with(" + "))
                        {
                            t.remove_prefix(3);
                            const int from = reg(t);
                            if (from >= 0 && t == ";" && state[size_t(from)] != kUnknown) state[32] = state[size_t(from)] + n;
                        }
                    }
                }
                else if (!line.drop && !s.starts_with("//"))
                {
                    std::string_view t = s;
                    const int to = reg(t);
                    if (to >= 0)
                    {
                        int64_t value = kUnknown;
                        if (t == " = ea;") value = state[32];
                        else if (to == 1 && t == " = PPC_LOAD_U32(ctx.r1.u32 + 0);" && state[1] != kUnknown && state[1] < 0) value = 0;    // the back chain
                        else if (t.starts_with(" = "))
                        {
                            t.remove_prefix(3);
                            const int from = reg(t);
                            int64_t n = 0;
                            if (from >= 0 && state[size_t(from)] != kUnknown)
                            {
                                if (t == ";") value = state[size_t(from)];
                                else if (t.starts_with(" + ") && number(t.substr(3), n) == t.data() + t.size() - 1) value = state[size_t(from)] + n;
                            }
                        }
                        state[size_t(to)] = value;
                    }
                    else
                    {
                        // Any other assignment to r1 on the line.
                        if ((line.def & kStack).any()) state[1] = kUnknown;
                    }
                }
                auto flow = [&](uint32_t t)
                    {
                        if (t >= in.size()) return;
                        State merged = state;
                        if (reached[t])
                            for (size_t n = 0; n < merged.size(); ++n)
                                if (merged[n] != in[t][n]) merged[n] = kUnknown;
                        if (!reached[t] || merged != in[t])
                        {
                            in[t] = merged;
                            reached[t] = true;
                            work.push_back(t);
                        }
                    };
                if (line.next) flow(k + 1);
                for (uint32_t t : line.to) flow(t);
            }
            return false;
        };
    size_t stackMovers = 0;
    std::string movers;
    for (bool grew = true; grew; )
    {
        grew = false;
        for (size_t i = 0; i < bodies.size(); ++i)
            if (!bodies[i].movesStack && movesStack(i))
            {
                bodies[i].movesStack = grew = true;
                ++stackMovers;
            }
    }

    for (size_t i = 0; i < bodies.size(); ++i)
        if (bodies[i].movesStack) movers += fmt::format("# moves r1: {:X} {}\n", functions[i].base, names[i]);

    // writes: what a call to the function can change in ctx.
    std::vector<std::vector<uint32_t>> callers(functions.size());
    for (size_t i = 0; i < bodies.size(); ++i)
    {
        bodies[i].writes = bodies[i].written - kStack;
        if (bodies[i].movesStack)
            bodies[i].writes |= kStack;
        for (const Line& line : bodies[i].lines)
        {
            if (line.callee == Callee::Direct)
                callers[size_t(line.target)].push_back(uint32_t(i));
            else if (line.callee != Callee::None)
                bodies[i].writes |= kAll;
        }
    }
    {
        std::vector<uint32_t> work(bodies.size());
        for (size_t i = 0; i < work.size(); ++i) work[i] = uint32_t(i);
        while (!work.empty())
        {
            const uint32_t i = work.back();
            work.pop_back();
            for (uint32_t c : callers[i])
            {
                const Regs merged = bodies[c].writes | (bodies[i].writes - kStack);     // r1: movesStack already followed the calls
                if (!(merged == bodies[c].writes))
                {
                    bodies[c].writes = merged;
                    work.push_back(c);
                }
            }
        }
    }

    // Which registers are live after each line, over the whole program. Everything only grows.
    Regs indirectResults;
    auto analyse = [&](Body& body) -> bool
        {
            bool grew = false;
            const Regs hardReturn = ((body.results | indirectResults) & body.writes) | (body.mentioned & kStack), softReturn = kResults & body.writes;
            auto& lines = body.lines;
            std::vector<Regs> hardIn(lines.size()), softIn(lines.size());
            for (bool again = true; again; )
            {
                again = false;
                for (size_t k = lines.size(); k-- != 0; )
                {
                    Line& line = lines[k];
                    Regs hard, soft;
                    if (line.next && k + 1 < lines.size()) { hard = hardIn[k + 1]; soft = softIn[k + 1]; }
                    for (uint32_t t : line.to)
                        if (t < lines.size()) { hard |= hardIn[t]; soft |= softIn[t]; }
                    line.hardOut = hard;
                    line.softOut = soft;
                    if (line.callee != Callee::None && line.callee != Callee::Direct)
                        line.hardOut = hard = hard & (kResults | kStack);  // anything else is a leftover (see the report)
                    if (line.callee == Callee::Direct)
                    {
                        const Body& callee = bodies[size_t(line.target)];
                        hard = (hard - callee.writes) | callee.hardIn;
                        soft = (soft - callee.writes) | callee.softIn;
                    }
                    else if (line.callee != Callee::None)
                    {
                        soft = line.callee == Callee::Indirect ? kArguments : kHostArguments;
                        if (line.callee == Callee::Hooked)
                        {
                            hard |= bodies[size_t(line.target)].hardIn;
                            soft |= bodies[size_t(line.target)].softIn;
                        }
                    }
                    hard = (hard - line.kill) | line.use;
                    soft = (soft - line.kill) | line.softUse;
                    if (line.returns) { hard |= hardReturn; soft |= softReturn; }
                    if (!(hard == hardIn[k]) || !(soft == softIn[k]))
                    {
                        hardIn[k] = hard;
                        softIn[k] = soft;
                        again = true;
                    }
                }
            }
            for (Line& line : lines)
            {
                if (line.callee == Callee::Direct || line.callee == Callee::Hooked)
                {
                    Regs& results = bodies[size_t(line.target)].results;
                    const Regs merged = results | line.hardOut;
                    if (!(merged == results)) { results = merged; grew = true; }
                }
                else if (line.callee == Callee::Indirect)
                {
                    const Regs merged = indirectResults | line.hardOut;
                    if (!(merged == indirectResults)) { indirectResults = merged; grew = true; }
                }
            }
            if (!lines.empty() && (!(body.hardIn == hardIn[0]) || !(body.softIn == softIn[0])))
            {
                body.hardIn = hardIn[0];
                body.softIn = softIn[0];
                grew = true;
            }
            return grew;
        };

    // Before anything is known about callees: reads of a scratch register after an unknown call come
    // from the function's own instructions. Compiled code has none; report them.
    std::string report = "# Reads, after an indirect call, an import or a host function, of a register that such a call leaves\n"
                         "# undefined (not r3, r4, f1-f4, v1-v4). volatile_as_local gives them an old value: check them.\n";
    size_t leftovers = 0;
    for (size_t i = 0; i < bodies.size(); ++i)
    {
        auto& lines = bodies[i].lines;
        std::vector<Regs> in(lines.size());
        auto after = [&](size_t k)
            {
                Regs live;
                if (lines[k].next && k + 1 < lines.size()) live = in[k + 1];
                for (uint32_t t : lines[k].to)
                    if (t < lines.size()) live |= in[t];
                return live;
            };
        for (bool again = true; again; )
        {
            again = false;
            for (size_t k = lines.size(); k-- != 0; )
            {
                Regs live = after(k);
                if (lines[k].callee != Callee::None) live = {};
                live = (live - lines[k].kill) | lines[k].use;
                if (!(live == in[k])) { in[k] = live; again = true; }
            }
        }
        if (!in.empty())
            bodies[i].ownIn = in[0];
        for (size_t k = 0; k < lines.size(); ++k)
        {
            if (lines[k].callee == Callee::None)
                continue;
            Regs left = after(k) - kResults - kStack;
            if (lines[k].callee == Callee::Direct)
                left = left & bodies[size_t(lines[k].target)].writes;
            if (!left.any())
                continue;
            ++leftovers;
            report += fmt::format("{:X} {} line {}{}:", functions[i].base, names[i], k + 1, lines[k].callee == Callee::Direct ? "d" : "");
            ForEach(left, [&](char kind, int n) { report += fmt::format(" {}{}", kind, n); });
            report += '\n';
        }
    }

    size_t rounds = 0;
    for (bool grew = true; grew; ++rounds)
    {
        grew = false;
        for (Body& body : bodies)
            grew |= analyse(body);
    }

    size_t copies = 0, raw = 0, saves = 0;

    // The return address: see the top of the file.
    auto linkToStack = [&](const Body& body, size_t k, std::string& s, const char* prefix)
        {
            const Line& line = body.lines[k];
            if (line.link)
            {
                size_t n = k + 1;
                while (n < body.lines.size() && body.lines[n].callee == Callee::None && body.lines[n].next && body.lines[n].to.empty() && n < k + 400) ++n;
                if (n >= body.lines.size() || body.lines[n].callee == Callee::None)
                    return;     // bcl 20,31,$+4 reads the program counter: the mflr after it needs ctx.lr
                const size_t value = s.find("0x");
                s = fmt::format("\tPPC_STACK_STORE_U32({}r1.u32 + -8, {});", prefix, s.substr(value, s.size() - value - 1));
            }
            else if (const size_t call = s.find("target = ctx.lr; ctx.lr = "); call != std::string::npos)
            {
                const size_t value = call + 26, end = s.find(';', value);       // blrl: calls through ctx.lr, which its mtlr set
                s = fmt::format("{}PPC_STACK_STORE_U32({}r1.u32 + -8, {});{}", s.substr(0, call + 17), prefix, s.substr(value, end - value), s.substr(end + 1));
            }
            else if (const size_t from = s.find(" = ctx.lr;"); from != std::string::npos && s.find("//") == std::string::npos)
                s = s.substr(0, from) + fmt::format(" = PPC_STACK_LOAD_U32({}r1.u32 + -8);", prefix);
            else if (s.starts_with("\tctx.lr = ") && !body.blrl)
                s = "\t// ctx.lr not kept";
        };
    Regs unusualReads;
    report += "# Functions that read a volatile register no call through a pointer passes (r0, r11, r12, f0, v0, v32-v63):\n"
                         "# if one of these is called through a pointer, that register is not passed to it. *: read by a function it calls.\n";
    for (size_t i = 0; i < bodies.size(); ++i)
    {
        Body& body = bodies[i];
        if (body.raw)
        {
            ++raw;
            const std::string text = std::move(texts[i]);
            std::string& o = texts[i];
            o.clear();
            for (size_t k = 0; k < body.lines.size(); ++k)
            {
                const Line& line = body.lines[k];
                std::string s = text.substr(line.begin, line.end - line.begin);
                linkToStack(body, k, s, "ctx.");
                o += s + "\n";
            }
            continue;
        }
        const Regs unusual = body.hardIn - kArguments - kStack;
        if (unusual.any())
        {
            unusualReads |= unusual;
            report += fmt::format("{:X} {}", functions[i].base, names[i]);
            ForEach(unusual, [&](char kind, int n) { report += fmt::format(" {}{}{}", kind, n, (body.ownIn & Range(kind, n, n)).any() ? "" : "*"); });
            report += '\n';
        }

        // Forward: which locals can be newer than ctx.
        auto& lines = body.lines;
        auto needed = [&](const Line& line) -> Regs
            {
                if (line.callee == Callee::Direct)
                    return bodies[size_t(line.target)].hardIn | bodies[size_t(line.target)].softIn | kStack;
                Regs s = line.hardOut | kStack | (line.callee == Callee::Indirect ? kArguments : kHostArguments);
                if (line.callee == Callee::Hooked)
                    s |= bodies[size_t(line.target)].hardIn | bodies[size_t(line.target)].softIn;
                return s;
            };
        auto changed = [&](const Line& line) { return line.callee == Callee::Direct ? bodies[size_t(line.target)].writes : kAll; };
        std::vector<bool> reached(lines.size(), false);
        std::vector<uint32_t> work{ 0 };
        if (!lines.empty()) reached[0] = true;
        while (!work.empty())
        {
            const uint32_t k = work.back();
            work.pop_back();
            const Line& line = lines[k];
            Regs out = line.dirty | line.def;
            if (line.callee != Callee::None)
                out = (out - needed(line)) - changed(line);
            auto flow = [&](uint32_t t)
                {
                    if (t >= lines.size()) return;
                    const Regs merged = lines[t].dirty | out;
                    if (!reached[t] || !(merged == lines[t].dirty))
                    {
                        lines[t].dirty = merged;
                        reached[t] = true;
                        work.push_back(t);
                    }
                };
            if (line.next) flow(k + 1);
            for (uint32_t t : line.to) flow(t);
        }

        const Regs results = ((body.results | indirectResults | kResults) & body.writes) | kStack;
        const std::string text = std::move(texts[i]);
        std::string& o = texts[i];
        o.clear();
        o.reserve(text.size() + text.size() / 8);
        auto copy = [&](const Regs& set, bool toContext)
            {
                std::string s;
                ForEach(set & body.mentioned, [&](char kind, int n)
                    {
                        s += toContext ? fmt::format("ctx.{0}{1} = {0}{1}; ", kind, n) : fmt::format("{0}{1} = ctx.{0}{1}; ", kind, n);
                        ++copies;
                    });
                return s;
            };
        // Non-volatile registers written so far, while still in the straight line from the entry.
        bool start = !contextFunctions.count(functions[i].base);
        std::set<std::string, std::less<>> written;
        auto savesNothing = [&](std::string_view s)
            {
                while (!s.empty() && s[0] == '\t') s.remove_prefix(1);
                if (s.starts_with("PPC_STORE_U64("))
                {
                    if (!s.starts_with("PPC_STORE_U64(ctx.r1.u32 + ") || !s.ends_with(".u64);")) return false;
                    const std::string_view name = s.substr(s.rfind(' ') + 1);
                    return !name.starts_with("ctx.") && !written.contains(name.substr(0, name.find('.')));
                }
                if (s.starts_with("PPC_GUEST_VSTORE(base + ((ctx.r1.u32 + "))
                {
                    const size_t from = s.find("simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v");
                    if (from == std::string_view::npos) return false;
                    const std::string_view name = s.substr(from + 57);
                    return !written.contains(name.substr(0, name.find('.')));
                }
                return false;
            };
        for (size_t k = 0; k < lines.size(); ++k)
        {
            const Line& line = lines[k];
            if (line.drop)
                continue;
            std::string rewritten = text.substr(line.begin, line.end - line.begin);
            linkToStack(body, k, rewritten, "ctx.");
            if (start)
            {
                std::string_view t = rewritten;
                while (!t.empty() && t[0] == '\t') t.remove_prefix(1);
                if (t.starts_with("loc_") || line.returns || !line.to.empty() || t.find('{') != std::string_view::npos && k > 1 && !t.ends_with("{};"))
                    start = false;
                else if (savesNothing(t))
                {
                    ++saves;
                    continue;
                }
                else if (!t.starts_with("//"))
                {
                    // Every local register the line names counts as written from here on.
                    for (size_t p = 0; p < t.size(); ++p)
                        if ((t[p] == 'r' || t[p] == 'f' || t[p] == 'v') && (p == 0 || (!IsWord(t[p - 1]) && t[p - 1] != '.')) && !t.starts_with("PPCRegister ") && !t.starts_with("PPCVRegister "))
                        {
                            size_t e = p + 1;
                            while (e < t.size() && t[e] >= '0' && t[e] <= '9') ++e;
                            if (e != p + 1) written.emplace(t.substr(p, e - p));
                        }
                }
            }
            for (const char* access : { "PPC_LOAD_U", "PPC_STORE_U" })
                for (size_t p = rewritten.find(access); p != std::string::npos; p = rewritten.find(access, p + 6))
                {
                    const size_t bracket = rewritten.find('(', p);
                    if (rewritten.compare(bracket, 14, "(ctx.r1.u32 + ") == 0 && (IsWord(rewritten[bracket + 14]) || rewritten[bracket + 14] == '-') &&
                        rewritten[bracket + 14] != 'r' && rewritten[bracket + 14] != 'c')
                        rewritten.insert(p + 4, "STACK_");
                }
            for (const char* access : { "PPC_GUEST_VLOAD(base + ((ctx.r1.u32 + ", "PPC_GUEST_VSTORE(base + ((ctx.r1.u32 + " })
                if (const size_t p = rewritten.find(access); p != std::string::npos)
                    rewritten.replace(p + 4, 5, "STACK");
            const std::string_view s = rewritten;
            std::string after;
            if (line.callee != Callee::None)
            {
                if (const std::string c = copy(line.dirty & needed(line), true); !c.empty())
                    o += "\t" + c + "\n";
                after = copy(changed(line) & (line.hardOut | (line.softOut & kResults)), false);
            }
            const std::string publish = line.returns ? copy(line.dirty & results, true) : std::string();
            if (line.returns && !publish.empty() && s == "}")
                o += "\t" + publish + "\n";

            size_t done = 0;
            const size_t back = line.returns && !publish.empty() ? s.find("return;") : std::string_view::npos;
            auto put = [&](size_t end)
                {
                    const std::string_view part = s.substr(done, end - done);
                    size_t from = 0;
                    ForEachToken(part, [&](size_t p, char, int, size_t)
                        {
                            o += part.substr(from, p - from);
                            from = p + 4;
                        });
                    o += part.substr(from);
                    done = end;
                };
            if (back != std::string_view::npos)
            {
                put(back);
                o += "{ " + publish + "return; }";
                done = back + 7;
            }
            put(s.size());
            o += '\n';
            if (!after.empty())
                o += "\t" + after + "\n";
            if (s.ends_with("PPC_FUNC_PROLOGUE();"))
            {
                const Regs in = body.hardIn | body.softIn;
                ForEach(body.mentioned, [&](char kind, int n)
                    {
                        const char* type = kind == 'v' ? "PPCVRegister" : "PPCRegister";
                        const Regs reg = Range(kind, n, n);
                        if ((in & reg).any())
                            o += fmt::format("\t{0} {1}{2} = ctx.{1}{2};\n", type, kind, n);
                        else
                            o += fmt::format("\t{0} {1}{2}{{}};\n", type, kind, n);
                    });
            }
        }
    }

    out.clear();
    println("{}{}", report, movers);
    SaveCurrentOutData("ppc_volatile_reads.txt");
    std::string returned;
    ForEach(indirectResults, [&](char kind, int n) { returned += fmt::format(" {}{}", kind, n); });
    fmt::println("volatile_as_local: {} functions, {} kept in ctx ({} lines not understood), {} copies, {} rounds; read after indirect calls:{}; {} reads of leftovers; {} saves left out; {} functions move r1",
        bodies.size(), raw, notUnderstood, copies, rounds, returned, leftovers, saves, stackMovers);
    return true;
}
