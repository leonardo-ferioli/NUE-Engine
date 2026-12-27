// Calls that wait, and where the guest goes on when it does not come back the way it went. The idea of comparing the return address after every call is common to the
// recompilers that docs/THIRD_PARTY_ARM.md names; the stack pointer beside the address, and what follows from the two for the host's stack, are NUE's.
//
// A host frame holds nothing of the guest (rule 3 of context.h), so whichever frame goes on, the guest does the same: what is decided here is only how much of the host's
// stack stays. The aim is that a guest which goes round for ever does it in the same piece of it, whatever it goes round through.
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>

namespace nue::legacy::arm {
namespace {

constexpr uint32_t kNobody = ~0u;
constexpr uint32_t kOwnDepth = 64;                              // that a run gets, also when the guest was as deep as it may be: an interrupt comes at any depth
constexpr uint32_t kSpareDepth = 1024;                          // above depth_limit, for that

uint32_t end_of(const A32Context& c) { return std::max(c.depth_end, c.depth_limit); }
bool in_exception(const A32Context& c) {
    switch (c.mode & kModeBits) {
        case kModeFiq: case kModeIrq: case kModeSupervisor: case kModeAbort: case kModeUndefined: return true;
        default: return false;
    }
}

struct Row { A32Function function; bool landing; };
Row row_of(A32Context& c, uint32_t key) {
    A32CacheLine& line = c.cache[a32_cache_line(key)];
    if (line.key != key && !a32_find_slow(c, key)) return {nullptr, false};
    if (line.landing > 1) line.landing = c.code && static_cast<const A32Code*>(c.code)->landing(key);
    return {line.function, line.landing != 0};
}
void run_there(A32Context& c, uint8_t* base) {
    const uint32_t key = c.r[15];
    if (const A32Function f = row_of(c, key).function) f(c, base);
    else c.host->miss(c, base, key);
}

// The innermost of the first `count` calls that waits for this place with this stack pointer.
uint32_t search(const A32Frame* frames, uint32_t count, uint32_t key, uint32_t sp) {
    for (uint32_t i = count; i-- > 0;) if (frames[i].key == key && frames[i].sp == sp) return i;
    return kNobody;
}

// The guest is in the middle of `function` with this stack pointer, and nobody waits for it there: longjmp, a coroutine. The innermost call that is not over by that.
uint32_t alive(const A32Context& c, uint32_t me, uint32_t sp, A32Function function) {
    // The very activation that goes on has a call waiting at another of its places. That call is over, and so are all that were made from it.
    if (const A32Code* const code = static_cast<const A32Code*>(c.code))
        for (uint32_t i = c.wall + 1; i <= me; ++i) if (c.frames[i].sp == sp && code->at(c.frames[i].key).function == function) return i - 1;
    // Otherwise a stack goes down: what waits with less than this has been thrown away. When that would be everything, the guest is on another stack.
    uint32_t i = me;
    while (i > c.wall && c.frames[i].sp < sp) --i;
    return c.frames[i].sp < sp ? me : i;
}

enum class Where { Here, Below, Run, Again };
// What the call `me` does about a guest that is somewhere else. Here: this is what it waited for. Below: this frame of the host is over, and one below it goes on. Run: the
// guest's code there is run from here.
Where where(A32Context& c, uint8_t* base, uint32_t me) {
    const uint32_t key = c.r[15], sp = c.r[13];
    const A32Frame mine = c.frames[me];
    if (mine.key == key && mine.sp == sp) return Where::Here;
    if (c.sought.level == me + 1 && c.sought.key == key && c.sought.sp == sp) {         // the call above this one has looked already
        if (me > c.sought.at) { c.sought.level = me; return Where::Below; }
        c.sought.level = 0;
        return mine.key == key ? Where::Here : Where::Run;
    }
    const auto below = [&](uint32_t at) { c.sought = {key, sp, at, me}; return Where::Below; };

    const Row row = row_of(c, key);
    const bool start = row.function && !row.landing;
    const uint32_t link = c.r[14] & 1 ? c.r[14] : c.r[14] & ~3u;                        // at the start of a function, where it will return to
    if (start && mine.key == link && mine.sp == sp) return Where::Run;                  // a jump through a pointer instead of a call: the most common of all
    if (const uint32_t at = search(c.frames, me, key, sp); at != kNobody) return below(at);
    if (start) if (const uint32_t at = search(c.frames, me, link, sp); at != kNobody) return below(at);       // the same, behind frames that were thrown away
    if (c.host->other_stack && c.host->other_stack(c, base)) return Where::Again;
    if (mine.key == key) return Where::Here;                                            // a function that leaves the stack pointer elsewhere on purpose
    if (row.landing) {
        const uint32_t at = alive(c, me, sp, row.function);
        return at == me ? Where::Run : below(at);
    }
    if (start) return Where::Run;
    for (uint32_t i = me; i-- > 0;) if (c.frames[i].key == key) return below(i);
    return Where::Run;                                                                  // where nothing begins: the console's `miss`
}

// The guest is as deep as it may be: every call of this run gives its place on the host's stack back, and the guest finds its way through the table from there. Not when the
// table lacks the places where they wait; then this is the moment at which one can still see who they are.
void before_a_drop(A32Context& c) {
    if (c.host->miss != a32_default_host().miss) return;                                // somebody who goes on from any place, like the interpreter
    for (uint32_t i = c.depth; i-- > c.run + 1;) {
        if (c.host->find(c, c.frames[i].key)) continue;
        stop("arm: %u calls of the guest wait at once, and there is no room for more. The host's stack cannot be dropped to go on, because the guest has to come back to %s, "
             "which is no entry of the table: recompile with landings = \"all\", or give A32Core a larger depth when the guest needs so many\n%s",
             c.depth, a32_where(c, c.frames[i].key).c_str(), a32_backtrace(c).c_str());
    }
}

// What a run changes in the context for its time, also when a C++ exception ends it.
struct Run {
    A32Context& c;
    const uint32_t depth = c.depth, limit = c.depth_limit, run = c.run, wall = c.wall;
    Run(A32Context& context, uint32_t until) : c(context) {
        const uint32_t end = end_of(c);
        if (depth + 1 >= end) stop("arm: %u calls of the guest wait, and the host calls the guest once more\n%s", depth, a32_backtrace(c).c_str());
        if (depth + kOwnDepth > limit) c.depth_limit = std::min(end, depth + kOwnDepth);
        c.frames[depth] = {until, c.r[13]};
        c.depth = depth + 1;
        c.run = depth;
        if (in_exception(c)) c.wall = depth;
    }
    ~Run() {
        c.depth = depth;
        c.depth_limit = limit;
        c.run = run;
        c.wall = wall;
    }
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;
};
}  // namespace

bool a32_resume(A32Context& c, uint8_t* base) {
    const uint32_t me = c.depth - 1;
    for (;;) {
        if (c.leaving) {
            if (c.leaving == 1 && c.depth == c.depth_limit) before_a_drop(c);
            return false;
        }
        switch (where(c, base, me)) {
            case Where::Here: return true;
            case Where::Below: return false;
            case Where::Run: run_there(c, base); break;
            case Where::Again: break;
        }
    }
}

bool a32_run(A32Context& c, uint8_t* base, uint32_t key, uint32_t until) {
    if (c.leaving) return false;
    const A32GuestMode mode(c);
    const Run run(c, until);
    c.r[15] = key;
    run_there(c, base);
    for (;;) {
        if (c.leaving == 1) c.leaving = 0;                                              // the host frames above this one are gone: on from c.r[15]
        if (c.leaving) return false;
        switch (where(c, base, run.depth)) {
            case Where::Here: return true;
            case Where::Below: return false;
            case Where::Run: run_there(c, base); break;
            case Where::Again: break;
        }
    }
}

// ---- places and stacks
A32Place::A32Place(A32Context& c) : c_(c), depth_(c.depth), key_(c.r[15]), sp_(c.r[13]) {
    if (depth_ >= end_of(c)) stop("arm: %u calls of the guest wait, and something interrupts the guest\n%s", depth_, a32_backtrace(c).c_str());
    c.frames[c.depth++] = {key_, sp_};
}
A32Place::~A32Place() { c_.depth = depth_; }
bool A32Place::here() const { return c_.r[15] == key_ && c_.r[13] == sp_ && !c_.leaving; }

bool a32_awaits(const A32Context& c, uint32_t key, uint32_t sp) { return search(c.frames, c.depth, key, sp) != kNobody; }
bool a32_awaits(const A32Calls& calls, uint32_t key, uint32_t sp) { return search(calls.frames, calls.depth, key, sp) != kNobody; }

A32Calls::A32Calls(uint32_t limit_) : own(new A32Frame[size_t(limit_) + kSpareDepth]), frames(own.get()), limit(limit_), end(limit_ + kSpareDepth) {}
void a32_change_calls(A32Context& c, A32Calls& from, A32Calls& to) {
    from.frames = c.frames;
    from.depth = c.depth;
    from.limit = c.depth_limit;
    from.end = c.depth_end;
    from.run = c.run;
    from.wall = c.wall;
    if (!to.frames) stop("arm: a change to the calls of a host stack that has none yet: A32Calls(limit) makes them");
    c.frames = to.frames;
    c.depth = to.depth;
    c.depth_limit = to.limit;
    c.depth_end = to.end;
    c.run = to.run;
    c.wall = to.wall;
    c.sought = {};
}

A32Core::A32Core(const A32Host& host, uint32_t depth) : cache_(new A32CacheLine[kA32CacheLines]), frames_(new A32Frame[size_t(depth) + kSpareDepth]) {
    static uint8_t* const none[kA32Pages] = {};
    c.host = &host;
    c.cache = cache_.get();
    c.frames = frames_.get();
    c.depth_limit = depth;
    c.depth_end = depth + kSpareDepth;
    c.read_pages = none;
    c.write_pages = none;
    c.mode = kModeSystem;
    c.budget = INT32_MAX;
    a32_forget(c);
}

}  // namespace nue::legacy::arm
