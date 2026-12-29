#include "performance.hpp"

namespace nue::legacy::dreamcast::system::onchip {

namespace {
constexpr uint32_t kEnable = 1u << 15, kStart = 1u << 14, kClear = 1u << 13, kFine = 1u << 8, kWhat = 0x3F;                       // PMCR
constexpr uint32_t kElapsedTime = 0x23;
constexpr uint64_t kFineSteps = 12;                                // in a processor cycle, when it counts in 24ths of a cycle of the bus
constexpr uint64_t kMask = (uint64_t(1) << 48) - 1;
constexpr uint32_t control(unsigned n) { return n ? kPmcr2 : kPmcr1; }
}  // namespace

bool Performance::counts(unsigned n) const {
    const uint32_t c = registers()[control(n)];
    return (c & (kEnable | kStart)) == (kEnable | kStart) && (c & kWhat) == kElapsedTime;
}

void Performance::follow(unsigned n) {
    Counter& c = counters_[n];
    const uint64_t now = wiring_.now(), passed = now - c.since;
    c.since = now;
    if (counts(n)) c.count = (c.count + passed * (registers()[control(n)] & kFine ? kFineSteps : 1)) & kMask;
}

uint32_t Performance::look(uint32_t address, bool) {
    if (address == kPmcr1 || address == kPmcr2) return registers()[address];
    const unsigned n = address >= kPmctr2h;
    follow(n);
    return uint32_t(address == kPmctr1h || address == kPmctr2h ? counters_[n].count >> 32 : counters_[n].count);
}

void Performance::write(uint32_t address, uint32_t value) {
    if (address != kPmcr1 && address != kPmcr2) return registers().only_shown(address, value);
    const unsigned n = address == kPmcr2;
    follow(n);
    if (value & kClear) counters_[n].count = 0;
    registers()[address] = value & ~kClear;
    if ((value & (kEnable | kStart)) == (kEnable | kStart) && (value & kWhat) != kElapsedTime)
        registers().refused(address, 0, "the program counts something else than time (cache misses, instructions, ...). Nobody counts that here: it stays as it is");
}

void Performance::reset() {
    for (Counter& c : counters_) c = {0, wiring_.now()};
}

}  // namespace nue::legacy::dreamcast::system::onchip
