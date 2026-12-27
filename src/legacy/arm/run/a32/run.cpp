// Calls that wait, and where the guest goes on when it does not come back the way it went. The idea of comparing the return address after every call is common to the
// recompilers that docs/THIRD_PARTY_ARM.md names; the stack pointer beside the address is NUE's.
#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/arm/stop.hpp"

namespace nue::legacy::arm {
namespace {
// How far down the waiting calls are looked at before a function is tried: a jump through a pointer is common, a return over a thousand calls is not.
constexpr uint32_t kNear = 1024;

// The call below `me` that waits for this place, or `me` when none does.
uint32_t awaited_below(const A32Context& c, uint32_t me, uint32_t limit, bool exact) {
    const uint32_t key = c.r[15], sp = c.r[13], end = me > limit ? me - limit : 0;
    for (uint32_t i = me; i-- > end;) if (c.frames[i].key == key && (!exact || c.frames[i].sp == sp)) return i;
    return me;
}
enum class Where { Here, Below, Nowhere };
Where look(const A32Context& c, uint32_t me, uint32_t limit) {
    const A32Frame& mine = c.frames[me];
    if (mine.key == c.r[15] && mine.sp == c.r[13]) return Where::Here;
    if (awaited_below(c, me, limit, true) != me) return Where::Below;
    if (mine.key == c.r[15]) return Where::Here;                                    // a function that leaves the stack pointer elsewhere on purpose
    return awaited_below(c, me, limit, false) != me ? Where::Below : Where::Nowhere;
}
// Runs what is at c.r[15]. False: nothing is, and somebody far below waits for this place (a return over very many calls).
bool go(A32Context& c, uint8_t* base, uint32_t me) {
    const uint32_t key = c.r[15];
    const A32CacheLine& line = c.cache[a32_cache_line(key)];
    if (const A32Function f = line.key == key ? line.function : a32_find_slow(c, key)) { f(c, base); return true; }
    if (look(c, me, c.depth) == Where::Below) return false;
    c.host->miss(c, base, key);
    return true;
}
}  // namespace

bool a32_resume(A32Context& c, uint8_t* base) {
    const uint32_t me = c.depth - 1;
    for (;;) {
        if (c.leaving) return false;
        switch (look(c, me, kNear)) {
            case Where::Here: return true;
            case Where::Below: return false;
            case Where::Nowhere: break;
        }
        if (!go(c, base, me)) return false;
    }
}

bool a32_run(A32Context& c, uint8_t* base, uint32_t key, uint32_t until) {
    if (c.leaving) return false;
    if (c.depth == c.depth_limit) stop("arm: %u guest calls wait, and the host calls the guest once more", c.depth);
    const A32GuestMode mode(c);
    const uint32_t me = c.depth;
    c.frames[c.depth++] = {until, c.r[13]};
    c.r[15] = key;
    for (bool first = true;; first = false) {
        if (c.leaving == 1) c.leaving = 0;                                          // the host frames above this one are gone: on from c.r[15]
        if (c.leaving) break;
        if (!first) {
            const Where where = look(c, me, kNear);
            if (where == Where::Here) { c.depth = me; return true; }
            if (where == Where::Below) break;
        }
        if (!go(c, base, me)) break;
    }
    c.depth = me;
    return false;
}

uint32_t a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments) {
    const uint32_t sp = c.r[13];
    uint32_t kept[8];
    for (uint32_t i = 0; i < 8; ++i) kept[i] = c.r[4 + i];
    if (arguments.size() > 4) {
        const uint32_t room = uint32_t(arguments.size() - 4) * 4;
        c.r[13] = (sp - room) & ~7u;
    }
    uint32_t n = 0;
    for (const uint32_t a : arguments) {
        if (n < 4) c.r[n] = a;
        else if (const uint32_t at = c.r[13] + (n - 4) * 4; base) a32_store<A32Memory::Flat, uint32_t>(c, base, at, a);
        else a32_store<A32Memory::Pages, uint32_t>(c, base, at, a);
        ++n;
    }
    c.r[14] = kA32HostKey;
    const bool arrived = a32_run(c, base, key, kA32HostKey);
    if (!arrived) return 0;
    c.r[13] = sp;
    for (uint32_t i = 0; i < 8; ++i) c.r[4 + i] = kept[i];
    return c.r[0];
}

A32Function a32_find_slow(A32Context& c, uint32_t key) {
    const A32Function f = c.host->find(c, key);
    if (f) c.cache[a32_cache_line(key)] = {key, 0, f};
    return f;
}
void a32_dispatch_miss(A32Context& c, uint8_t* base, uint32_t key) { c.host->miss(c, base, key); }
void a32_forget(A32Context& c) { for (uint32_t i = 0; i < kA32CacheLines; ++i) c.cache[i] = {i ^ 1, 0, nullptr}; }        // a key that belongs to another line

A32Core::A32Core(const A32Host& host, uint32_t depth) : cache_(new A32CacheLine[kA32CacheLines]), frames_(new A32Frame[depth]) {
    static uint8_t* const none[kA32Pages] = {};
    c.host = &host;
    c.cache = cache_.get();
    c.frames = frames_.get();
    c.depth_limit = depth;
    c.read_pages = none;
    c.write_pages = none;
    c.mode = kModeSystem;
    c.budget = INT32_MAX;
    a32_forget(c);
}

}  // namespace nue::legacy::arm
