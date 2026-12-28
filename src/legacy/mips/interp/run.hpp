// The members of Interpreter: how a program is walked through. Included by the .cpp files that instantiate it (r3000a_ps1.cpp, ...), and by whoever has a memory of their own.
#pragma once

#include "access.hpp"
#include "coprocessors.hpp"
#include "flow.hpp"
#include "integer.hpp"
#include "system.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::mips {

namespace interp {

template <class Context> constexpr Profile profile_of() {
    if constexpr (std::is_same_v<Context, Vr4300Context>) return Profile::vr4300;
    else if constexpr (std::is_same_v<Context, R5900Context>) return Profile::r5900;
    else if constexpr (std::is_same_v<Context, AllegrexContext>) return Profile::allegrex;
    else return Profile::r3000a;
}

// Everything that is no jump: the groups in turn. False when nobody knows the word.
template <class Memory, class Context> inline bool execute(Frame<Context>& f) {
    if (integer(f) || access<Memory>(f) || system(f) || coprocessors<Memory>(f)) return true;
    if constexpr (std::is_same_v<Context, Vr4300Context>) return floating(f);
    else if constexpr (std::is_same_v<Context, R5900Context>) return floating(f) || emotion(f) || parallel(f) || vector0(f);
    else if constexpr (std::is_same_v<Context, AllegrexContext>) return floating(f) || additions(f) || vector(f);
    else return false;
}

// R3000A: the register that this instruction writes one instruction late, or 0. lb to lwr, mfc0, mfc2, cfc2
inline unsigned loads_late(Word w) {
    if ((w.op() >= 0x20 && w.op() <= 0x26) || (w.op() == 0x10 && w.rs() == 0) || (w.op() == 0x12 && (w.rs() == 0 || w.rs() == 2))) return w.rt();
    return 0;
}
inline bool merges(Word w) { return w.op() == 0x22 || w.op() == 0x26; }                          // lwl, lwr: they take the value on its way

// A jump that is taken whatever the registers hold, and that writes no link: j, b, and the forms of the other branches that compare a register with itself, or $0 with 0
inline bool always(Word w) {
    switch (w.op()) {
    case 0x02: return true;
    case 0x01: return w.rs() == 0 && (w.rt() == 1 || w.rt() == 3);
    case 0x04: case 0x14: return w.rs() == w.rt();
    case 0x06: case 0x16: return w.rs() == 0;
    default: return false;
    }
}

// PSP: c.<condition>.s, and bc1f, bc1t and their likely forms
inline bool compares(Word w) { return w.op() == 0x11 && w.rs() == 0x10 && w.function() >= 0x30; }
inline bool asks_condition(Word w) { return w.op() == 0x11 && w.rs() == 0x08 && w.rt() <= 3; }

}  // namespace interp

template <class Context, class Memory>
Interpreter<Context, Memory>::Interpreter(const FunctionTable<Context>* table, InterpreterOptions options) : table_(table), options_(std::move(options)) {
    constexpr Profile own = interp::profile_of<Context>();
    if (options_.profile == Profile::none) options_.profile = own;
    if (options_.profile != own && !(own == Profile::r3000a && options_.profile == Profile::iop)) {
        fatal("mips: an interpreter for the %s was given the context of the %s", profile_name(options_.profile), profile_name(own));
    }
}

template <class Context, class Memory> void Interpreter<Context, Memory>::step(Context& ctx, uint8_t* base, Pending& pending) const {
    using namespace interp;
    const uint32_t pc = ctx.pc;
    const Word word{load_memory<Memory, uint32_t>(base, pc)};
    const uint32_t next = pending.slot && pending.taken ? pending.target : pc + 4;
    uint64_t a = lo64(ctx.r[word.rs()]), b = lo64(ctx.r[word.rt()]);
    if constexpr (mips1<Context>) {
        if (pending.late) {
            // The register was read above as it was; now the load arrives. Another load of the same register right behind it makes that it never does.
            if (loads_late(word) != pending.late) ctx.r[pending.late].u32 = pending.late_value;
            else if (merges(word)) b = uint64_t(int64_t(int32_t(pending.late_value)));
            pending.late = 0;
        }
    }
    Frame<Context> f{ctx, base, pending, options_, word, pc, next, a, b};
    if constexpr (std::is_same_v<Context, AllegrexContext>) {
        f.behind_compare = pending.compared;
        pending.compared = f.before_branch = next == pc + 4 && compares(word) && asks_condition(Word{load_memory<Memory, uint32_t>(base, next)});
    }
    pending.slot = pending.taken = false;

    const bool counts = options_.checkpoints && ctx.slice;
    if (counts) ctx.slice->left -= cost(options_.profile, word);
    if (flow(f)) {
        if (f.skips && counts) ctx.slice->left -= cost(options_.profile, Word{load_memory<Memory, uint32_t>(base, next)});
        return;
    }
    if (word.bits != 0 && !execute<Memory>(f)) {
        char text[64];
        std::snprintf(text, sizeof text, "the word %08X, no instruction of the %s,", unsigned(word.bits), profile_name(options_.profile));
        ctx.host->unimplemented(ctx, pc, text);
    }
    if (!f.asked) ctx.pc = next;
}

template <class Context, class Memory> typename Interpreter<Context, Memory>::Gap Interpreter<Context, Memory>::gap_around(uint32_t address) const {
    const uint32_t mask = table_->mask(), at = address & mask;
    Gap gap{0, uint64_t(mask) + 1};
    for (const typename FunctionTable<Context>::Placed& p : table_->placed()) {
        if (!p.section->resumable) continue;
        const uint64_t begin = p.address & mask, end = begin + p.section->size;
        if (at >= end) gap.begin = std::max(gap.begin, end);
        else if (at < begin) gap.end = std::min(gap.end, begin);
        else return {};
    }
    return gap;
}

template <class Context, class Memory> bool Interpreter<Context, Memory>::may_run(uint32_t address) const {
    if (address & 3) return false;
    if (options_.code.empty()) return address < 0xFFFFFF00u;
    const uint32_t at = Memory::fold(address);
    for (const interp::CodeRange& r : options_.code) if (at >= r.begin && at < r.end) return true;
    return false;
}

// Whether the one to whom this address belongs looks at ctx.pc when a call comes back: the host does, and code made with checked returns.
template <class Context, class Memory> bool Interpreter<Context, Memory>::looks_back(uint32_t back) const {
    if (table_) for (const typename FunctionTable<Context>::Placed& p : table_->placed()) if (((back - p.address) & table_->mask()) < p.section->size) return p.section->resumable;
    return true;
}

// Whether the jump that went back from `jump` to `target` closes a loop with nothing in it, which waits for an interrupt. Then the time goes on to the end of the slice, where the next thing happens, instead of turn by
// turn (MIPS_IDLE in recomp.h, FunctionWriter::loop).
template <class Context, class Memory> bool Interpreter<Context, Memory>::idles(const uint8_t* base, uint32_t target, uint32_t jump) const {
    constexpr uint32_t kLongest = 64;                                                             // bytes of nop that somebody might have written into such a loop
    if (target > jump || jump - target > kLongest || !interp::always({load_memory<Memory, uint32_t>(base, jump)})) return false;
    for (uint32_t at = target; at <= jump + 4; at += 4) if (at != jump && load_memory<Memory, uint32_t>(base, at) != 0) return false;
    return true;
}

// The walk of run and fallback. `nested`: translated code called what is interpreted here, and its callers are on the host's stack.
template <class Context, class Memory> bool Interpreter<Context, Memory>::go(Context& ctx, uint8_t* base, uint32_t until, bool nested) const {
    Pending pending;
    Gap gap;                                                                                      // where code that can be entered in the middle is not: to find out costs a walk over the sections
    bool ran = false, arrived = true, jumped = false;                                             // arrived: control did not come from the instruction above. jumped: by a jump that was interpreted
    const bool counts = options_.checkpoints && ctx.slice;
    for (;;) {
        if (!pending.slot) {
            const uint32_t pc = ctx.pc;
            if (pc == until) break;
            if (nested && !ran) {
                if (!may_run(pc)) return false;                                                   // whoever asked has looked in the table already
            } else {
                if (jumped && counts && ctx.slice->left < 0) {
                    settle(ctx, pending);
                    leave_guest(ctx);
                    ctx.host->checkpoint(ctx, base);
                    enter_guest(ctx);
                    gap = {};
                    arrived = true;
                    jumped = false;
                    continue;
                }
                if (table_ && !(pc & 3)) {
                    if (Function<Context>* f = table_->find(pc)) {
                        settle(ctx, pending);
                        f(ctx, base);
                        gap = {};
                        arrived = true;
                        jumped = false;
                        continue;
                    }
                    if (arrived && !gap.has(pc & table_->mask())) {
                        if (table_->containing(pc)) {
                            settle(ctx, pending);
                            if (nested && looks_back(until)) return true;                         // one of the callers has the label, or in the end FunctionTable::run enters it
                            if (table_->enter(ctx, base)) { gap = {}; continue; }
                        }
                        gap = gap_around(pc);
                    }
                }
                if (!may_run(pc)) {
                    settle(ctx, pending);
                    if (nested && looks_back(until)) return true;
                    ctx.host->missing(ctx, base);
                    gap = {};
                    arrived = true;
                    jumped = false;
                    continue;
                }
            }
        }
        const uint32_t at = ctx.pc;
        const bool taken = pending.slot && pending.taken;
        step(ctx, base, pending);
        ran = true;
        jumped = taken;
        arrived = taken || ctx.pc != at + 4;
        if (jumped && counts && ctx.slice->left >= 0 && idles(base, ctx.pc, at - 4)) ctx.slice->left = -1;
    }
    settle(ctx, pending);
    return true;
}

template <class Context, class Memory> void Interpreter<Context, Memory>::run(Context& ctx, uint8_t* base, uint32_t until) const { go(ctx, base, until, false); }
template <class Context, class Memory> bool Interpreter<Context, Memory>::fallback(Context& ctx, uint8_t* base) const { return go(ctx, base, lo32(ctx.r[31]), true); }

}  // namespace nue::legacy::mips
