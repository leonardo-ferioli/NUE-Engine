#include "places.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>

namespace nue::legacy::arm::a64_run {

Places::Places() { for (Side& s : sides_) make_room(s, 1); }

void Places::make_room(Side& s, uint32_t count) {
    if (count <= s.room) return;
    s.room = std::max(count, s.room ? 2 * s.room : 16);
    all_.push_back(std::make_unique<Row[]>(s.room));
    s.own = all_.back().get();
    // Before the count and the guesses that need the room: a reader takes those first and the rows after them.
    s.rows.store(s.own, std::memory_order_release);
}
bool Places::search(const Side& s, uint64_t address, Place& place) {
    uint32_t low = 0, high = s.count.load(std::memory_order_acquire);       // the last one that does not begin behind the address
    const Row* const rows = s.rows.load(std::memory_order_acquire);
    while (high - low > 1) {
        const uint32_t middle = (low + high) / 2;
        (rows[middle].image.load(std::memory_order_acquire) <= address ? low : high) = middle;
    }
    return is(rows[low], address, place);
}

void Places::replace(std::span<const Place> places) {
    if (places.size() > 0xFFFF) stop("arm: %zu modules in one process", places.size());
    const uint64_t version = version_.load(std::memory_order_relaxed);      // nobody else writes it
    Side& s = sides_[(version + 1) & 1];
    make_room(s, uint32_t(places.size()));
    uint64_t most[kMask + 1] = {};                                          // of two modules in one unit, the one with more of it
    uint16_t guess[kMask + 1] = {};
    for (uint32_t i = 0; i < places.size(); ++i) {
        const Place& p = places[i];
        s.own[i].image.store(p.image, std::memory_order_release);
        s.own[i].bytes.store(p.bytes, std::memory_order_release);
        s.own[i].table.store(p.table, std::memory_order_release);
        if (!p.bytes) continue;
        for (uint64_t unit = p.image >> kUnit; unit <= (p.image + p.bytes - 1) >> kUnit; ++unit) {
            const uint64_t from = std::max(p.image, unit << kUnit), last = std::min(p.image + p.bytes - 1, ((unit + 1) << kUnit) - 1);
            if (last - from + 1 > most[unit & kMask]) { most[unit & kMask] = last - from + 1; guess[unit & kMask] = uint16_t(i + 1); }
        }
    }
    for (uint32_t i = uint32_t(places.size()); i < s.room; ++i) s.own[i].bytes.store(0, std::memory_order_release);
    s.count.store(uint32_t(places.size()), std::memory_order_release);
    for (uint32_t i = 0; i <= kMask; ++i) s.guess[i].store(guess[i], std::memory_order_release);
    version_.store(version + 1, std::memory_order_release);
}

}  // namespace nue::legacy::arm::a64_run
