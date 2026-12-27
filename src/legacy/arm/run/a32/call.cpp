// The host calls a function of the guest, and what a context has of the table of functions.
#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::arm {

bool a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments, uint32_t& result) {
    const uint32_t sp = c.r[13], place = c.r[15];               // `svc` and `poll` look at r15 afterwards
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
    if (!a32_run(c, base, key, kA32HostKey)) return false;
    c.r[13] = sp;
    c.r[15] = place;
    for (uint32_t i = 0; i < 8; ++i) c.r[4 + i] = kept[i];
    result = c.r[0];
    return true;
}
uint32_t a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments) {
    uint32_t result = 0;
    return a32_call(c, base, key, arguments, result) ? result : 0;
}

A32Function a32_find_slow(A32Context& c, uint32_t key) {
    const A32Function f = c.host->find(c, key);
    if (f) c.cache[a32_cache_line(key)] = {key, 2, f};          // 2: whether it is a landing has not been asked yet (run.cpp)
    return f;
}
void a32_dispatch_miss(A32Context& c, uint8_t* base, uint32_t key) { c.host->miss(c, base, key); }
void a32_forget(A32Context& c) { for (uint32_t i = 0; i < kA32CacheLines; ++i) c.cache[i] = {i ^ 1, 0, nullptr}; }        // a key that belongs to another line
void a32_wrote_code(A32Context& c, uint32_t address, uint32_t bytes) {
    if (c.code && static_cast<A32Code*>(c.code)->forget(address, bytes)) a32_forget(c);
}

bool a32_read_pages(const void* from, uint32_t address, void* out, uint32_t bytes) {
    const A32Context& c = *static_cast<const A32Context*>(from);
    uint8_t* to = static_cast<uint8_t*>(out);
    while (bytes) {
        const uint8_t* const page = address < kA32PagedBytes ? c.read_pages[address >> kA32PageShift] : nullptr;
        if (!page) return false;
        const uint32_t offset = address & (kA32PageBytes - 1), n = std::min(bytes, kA32PageBytes - offset);
        std::memcpy(to, page + offset, n);
        to += n;
        address += n;
        bytes -= n;
    }
    return true;
}
bool a32_read_flat(const void* from, uint32_t address, void* out, uint32_t bytes) {
    std::memcpy(out, static_cast<const uint8_t*>(from) + address, bytes);
    return true;
}

}  // namespace nue::legacy::arm
