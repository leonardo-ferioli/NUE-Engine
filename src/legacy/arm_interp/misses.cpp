#include "misses.hpp"
#include "nue_legacy/arm/stop.hpp"
#include "nue_legacy/arm_interp/interp.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <vector>

namespace nue::legacy::arm {
namespace interp {
namespace {

// A table that only grows, so that looking needs no lock: a word is 0, or the key turned over (no key is ~0) with what is known about it above.
constexpr uint32_t kSlots = 1u << 15, kMost = kSlots / 4 * 3, kSaid = 64;
constexpr uint64_t kBehindACall = uint64_t(1) << 32;
std::atomic<uint64_t> g_seen[kSlots];
std::atomic<uint32_t> g_count{0};

// Is the instruction before this place a call? Then a function does not begin there: one comes back to it. Only the page of the place itself is looked at.
bool behind_a_call(const A32Context& c, const uint8_t* base, uint32_t key) {
    const uint32_t at = key & ~1u;
    if ((at & 0xFFF) < 4) return false;
    uint32_t w = 0;
    if (base) a32_read_flat(base, at - 4, &w, 4);
    else if (!a32_read_pages(&c, at - 4, &w, 4)) return false;
    if (key & 1) {
        const uint32_t first = w & 0xFFFF, second = w >> 16;
        return ((first & 0xF800) == 0xF000 && ((second & 0xF800) == 0xF800 || (second & 0xF801) == 0xE800)) || (second & 0xFF87) == 0x4780;        // bl, blx; blx rN
    }
    return w >> 25 == 0x7D || (w >> 28 != 15 && ((w & 0x0F000000) == 0x0B000000 || (w & 0x0FFFFFF0) == 0x012FFF30));                            // blx; bl, blx rN
}

}  // namespace

void note(A32Context& c, const uint8_t* base, uint32_t key) {
    const uint32_t mark = ~key;
    if (!mark) return;
    uint32_t slot = (mark ^ mark >> 15) & (kSlots - 1);
    for (;; slot = (slot + 1) & (kSlots - 1)) {
        uint64_t there = g_seen[slot].load(std::memory_order_relaxed);
        if (uint32_t(there) == mark) return;
        if (there) continue;
        if (g_count.load(std::memory_order_relaxed) >= kMost) {
            if (first_time("arm_interp misses")) nue_log_write(NUE_LOG_WARN, "arm", nullptr, 0, "%u places were interpreted, and no more are written down", kMost);
            return;
        }
        const uint64_t mine = mark | (behind_a_call(c, base, key) ? kBehindACall : 0);
        if (!g_seen[slot].compare_exchange_strong(there, mine, std::memory_order_relaxed)) {
            if (uint32_t(there) == mark) return;                // another thread was faster, with the same key or another one
            continue;
        }
        const uint32_t count = g_count.fetch_add(1, std::memory_order_relaxed);
        if (count < kSaid) {
            nue_log_write(NUE_LOG_INFO, "arm", nullptr, 0, "%08x (%s) has no translation and is interpreted%s", key & ~1u, key & 1 ? "thumb" : "arm", mine & kBehindACall ? "; it is behind a call" : "");
        } else if (count == kSaid) nue_log_write(NUE_LOG_INFO, "arm", nullptr, 0, "more code is interpreted, which only a32_write_misses names");
        return;
    }
}

}  // namespace interp

void a32_write_misses(const char* path) {
    std::vector<uint64_t> keys;
    for (const std::atomic<uint64_t>& slot : interp::g_seen) if (const uint64_t v = slot.load(std::memory_order_relaxed)) keys.push_back((v & interp::kBehindACall) | uint32_t(~uint32_t(v)));
    std::sort(keys.begin(), keys.end(), [](uint64_t a, uint64_t b) { return uint32_t(a) < uint32_t(b); });
    std::FILE* const file = std::fopen(path, "wb");
    bool good = file != nullptr;
    if (file) {
        good = std::fprintf(file, "# what nue::legacy::arm::a32_interpret ran, for entries_file of nue_arm_recomp\n") > 0;
        for (const uint64_t v : keys) good = std::fprintf(file, "%08x%s\n", uint32_t(v), v & interp::kBehindACall ? "  behind a call: landing_points says the same and leaves the function whole" : "") > 0 && good;
        good = std::fclose(file) == 0 && good;
    }
    if (!good) nue_log_write(NUE_LOG_ERROR, "arm", nullptr, 0, "cannot write %s", path);
}

}  // namespace nue::legacy::arm
