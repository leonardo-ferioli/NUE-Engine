// The way through the program: which instruction comes next, calls, returns, and who goes on when the guest is somewhere else.
//
// A call leaves a frame (code.h, a32_enter), whoever is called. When the callee has a translation it runs on the host's stack like any other; when it has none, this same loop goes on
// in it, and the call takes 8 bytes of A32Context::frames and nothing of the host's stack. Those frames, from floor_ on, are this run's own. A host function that is recompiled code
// finds out with a32_back that its callee did not come back; here land() asks the same questions for the frames without a host function.
//
// Where nobody waits and no function begins, the run time asks the console's `miss`, which is this interpreter: it can go on at any place. What is to be decided is only which calls are
// over, so that a guest that goes round for ever does it with the same few frames. The rule is the run time's (run/a32/run.cpp, alive()): a stack goes down, so a call that waits with a
// lower stack pointer than the guest has now has been thrown away.
#pragma once
#include "arm.hpp"
#include "misses.hpp"
#include "thumb.hpp"

#include <algorithm>

namespace nue::legacy::arm::interp {

// The function of a key, if somebody has it. A run that begins at such a key does not ask: whoever began it wants it interpreted.
template <int kArch, A32Memory kModel> inline A32Function Core<kArch, kModel>::covered(uint32_t key) {
    const A32CacheLine& line = c.cache[a32_cache_line(key)];
    if (line.key == key) return line.function;
    Stranger& s = strangers_[(key >> 1 ^ key >> 5) & (kStrangers - 1)];
    if (s.key == key && s.left) { --s.left; return nullptr; }
    const A32Function f = a32_find_slow(c, key);
    if (!f) s = {key, kAskAgain};
    return f;
}

// The next instruction is there, and it is ours.
template <int kArch, A32Memory kModel> inline bool Core<kArch, kModel>::at(uint32_t key) {
    pc_ = key & 1 ? key & ~1u : key & ~3u;
    thumb_ = key & 1;
    if (costs_) cost_ = std::max<int32_t>(1, (thumb_ ? costs_->thumb_s : costs_->arm_s)[pc_ >> 24]);
    return true;
}

// ---- straight on, and round the loops: until something else happens than an instruction or a branch in the same state to code that has no translation
template <int kArch, A32Memory kModel> inline bool Core<kArch, kModel>::branch_here() {
    if ((to_ & 1) != uint32_t(thumb_) || top_waits(to_, c.r[13]) || covered(to_)) return false;
    time_branch();
    c.r[15] = to_;                                              // for the texts of stops: where the guest went last
    return at(to_);
}
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::arm_stretch(bool charged) {
    uint32_t done = 0;
    Go go;
    for (;; charged = false) {
        if (!charged && (c.budget -= cost_) <= 0) [[unlikely]] { go = Go::Poll; break; }
        ++done;
        go = arm(ld32(pc_));
        if (go == Go::On) [[likely]] { pc_ += 4; continue; }
        if (go != Go::Near || !branch_here()) break;
    }
    count_ += done;
    return go;
}
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::thumb_stretch(bool charged) {
    uint32_t done = 0;
    Go go;
    for (;; charged = false) {
        if (!charged && (c.budget -= cost_) <= 0) [[unlikely]] { go = Go::Poll; break; }
        ++done;
        go = thumb(a32_load<kModel, uint16_t>(c, base, pc_));
        if (go == Go::On) [[likely]] { pc_ += size_; continue; }
        if (go != Go::Near || !branch_here()) break;
    }
    count_ += done;
    return go;
}

// Nobody waits for the guest where it is, and it goes on there. The calls that this shows to be over are dropped. False: calls of others are among them, and one below has to go on.
template <int kArch, A32Memory kModel> bool Core<kArch, kModel>::settle(uint32_t key, uint32_t sp) {
    uint32_t alive = c.depth;                                   // one above the innermost call that is not over
    while (alive > c.wall + 1 && c.frames[alive - 1].sp < sp) --alive;
    if (alive && c.frames[alive - 1].sp < sp) alive = c.depth;  // all of them: the guest is on another stack, and will be back
    c.sought.level = 0;
    if (alive >= floor_ || c.host->miss == a32_default_host().miss) {                                        // without an interpreter as `miss` nobody else could go on there
        c.depth = std::max(alive, floor_);
        return at(key);
    }
    // The host functions down to that call return one after the other, and its owner asks `miss` for the place. That is what a32_resume does when it has found out by itself.
    c.depth = floor_;
    c.sought = {key, sp, alive - 1, floor_};
    c.r[15] = key;
    return false;
}

// The guest went to c.r[15], and not by a branch: who goes on? True: this run, and pc_ is there. False: whoever called it.
template <int kArch, A32Memory kModel> bool Core<kArch, kModel>::land() {
    constexpr uint32_t kNobody = ~0u;
    for (;;) {
        if (c.leaving) {                                        // the end of the guest, or of the host's stack: every call returns
            while (c.depth > floor_) a32_back(c, base, c.frames[c.depth - 1].key);
            return false;
        }
        const uint32_t key = c.r[15], sp = c.r[13];
        if (top_waits(key, sp)) {                               // the usual return
            if (c.depth == floor_) return false;
            --c.depth;
            if (!covered(key)) return at(key);
        }
        if (covered(key)) {                                     // a translated function, or a place in the middle of one
            if (c.depth == floor_) return false;
            const uint32_t back = c.frames[c.depth - 1].key;    // it runs in the place of the one that went there; a32_resume knows what else it can be
            if (a32_back(c, base, back) && !covered(back)) return at(back);
            strangers_ = {};
            continue;
        }
        uint32_t who = kNobody;
        for (uint32_t i = c.depth; i-- > 0;) if (c.frames[i].key == key && c.frames[i].sp == sp) { who = i; break; }
        if (who == kNobody) {
            if (c.host->other_stack && c.host->other_stack(c, base)) { strangers_ = {}; continue; }         // this stack was away, and the guest is where c.r[15] says now
            for (uint32_t i = c.depth; i-- > 0;) if (c.frames[i].key == key) { who = i; break; }            // a function that leaves the stack pointer elsewhere on purpose
        }
        if (who == kNobody) {
            if (c.depth && c.r[14] == c.frames[c.depth - 1].key && sp == c.frames[c.depth - 1].sp) note(c, base, key);       // the start of a function, reached through a pointer
            return settle(key, sp);
        }
        if (who < floor_) { c.depth = floor_; return false; }
        c.depth = who;
        return at(key);
    }
}

// A call, of whoever it is. True: this run goes on, in the callee or behind the call.
template <int kArch, A32Memory kModel> bool Core<kArch, kModel>::call(uint32_t key, uint32_t back) {
    // Calls of this run that can no longer be waiting: those with a lower stack pointer, and an older one from this very place, for it would be the same activation.
    for (uint32_t i = c.depth; i > floor_ && c.frames[i - 1].sp <= c.r[13]; --i) if (c.frames[i - 1].sp < c.r[13] || c.frames[i - 1].key == back) c.depth = i - 1;
    const A32Function function = covered(key);
    if (!a32_enter(c, key, back)) return land();
    c.r[15] = key;
    if (!function) {
        note(c, base, key);
        return at(key);
    }
    function(c, base);
    strangers_ = {};                                            // it may have loaded code
    if (a32_back(c, base, back) && !covered(back)) return at(back);
    return land();
}

template <int kArch, A32Memory kModel> uint64_t Core<kArch, kModel>::run(uint32_t start) {
    floor_ = c.depth;
    c.r[15] = start;
    if (!settle(start, c.r[13])) return 0;                      // it is the place of a call further down, and those above it are over
    bool charged = false;                                       // the instruction at pc_ has been paid for: its poll was before it, as in recompiled code
    for (;;) {
        const Go go = thumb_ ? thumb_stretch(charged) : arm_stretch(charged);
        charged = false;
        bool here = true;
        switch (go) {
            case Go::Poll: {
                const uint32_t place = key();
                c.r[15] = place;
                c.host->poll(c, base);
                strangers_ = {};
                charged = c.r[15] == place && !c.leaving;
                here = charged || land();
                break;
            }
            case Go::Svc: {
                const uint32_t behind = next();
                time_branch();
                c.r[15] = behind;
                c.host->svc(c, base, to_);
                strangers_ = {};
                here = c.r[15] == behind && !c.leaving ? at(behind) : land();
                break;
            }
            case Go::Near:                                      // into the other state, back to a call that waits, or into a translated function
                time_branch();
                c.r[15] = to_;
                here = top_waits(to_, c.r[13]) || covered(to_) ? land() : at(to_);
                break;
            case Go::Far:
                time_branch();
                c.r[15] = to_;
                here = land();
                break;
            case Go::Call:
                time_branch();
                here = call(to_, back_);
                break;
            default: here = land(); break;                      // Left
        }
        if (!here) return count_;
    }
}

// One of the interpreters. The memory is flat when there is an arena, as for recompiled code.
template <int kArch> uint64_t run_core(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs) {
    if (base) return Core<kArch, A32Memory::Flat>(c, base, costs).run(key);
    return Core<kArch, A32Memory::Pages>(c, base, costs).run(key);
}

}  // namespace nue::legacy::arm::interp
