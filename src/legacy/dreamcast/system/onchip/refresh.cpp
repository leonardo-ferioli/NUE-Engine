#include "refresh.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::onchip {

namespace {
constexpr uint32_t kMatched = 1u << 7, kMatchInterrupt = 1u << 6, kTooMany = 1u << 2, kTooManyInterrupt = 1u << 1, kLimit512 = 1u << 0;                    // RTCSR
constexpr uint32_t kFlags = kMatched | kTooMany;
}  // namespace

uint64_t Refresh::period() const {
    constexpr uint16_t kDividers[8] = {0, 4, 16, 64, 256, 1024, 2048, 4096};
    return kBus * kDividers[registers()[kRtcsr] >> 3 & 7];
}

void Refresh::follow() {
    Registers& r = registers();
    const uint64_t each = period();
    if (!each) return;
    const uint64_t tick = wiring_.now() / each;
    uint64_t passed = tick - std::min(since_, tick);
    since_ = tick;
    // It counts up to RTCOR, and begins again at 0. Above RTCOR it goes on to 255 first.
    const uint32_t count = r[kRtcnt], last = r[kRtcor];
    const uint64_t first = count <= last ? last - count + 1 : 256 - count + last + 1;
    if (passed < first) { r[kRtcnt] = uint32_t(count + passed) & 0xFF; return; }
    passed -= first;
    const uint64_t times = 1 + passed / (last + 1), counted = r[kRfcr] + times, limit = r[kRtcsr] & kLimit512 ? 512 : 1024;
    r[kRtcnt] = uint32_t(passed % (last + 1));
    r[kRfcr] = uint32_t(counted % limit);
    r[kRtcsr] |= kMatched | (counted >= limit ? kTooMany : 0);
}

uint32_t Refresh::look(uint32_t address, bool) {
    follow();
    return registers()[address];
}

// Each is written with a pattern in its high bits, without which nothing happens.
void Refresh::write(uint32_t address, uint32_t value) {
    Registers& r = registers();
    if (address == kRfcr ? value >> 10 != 0x29 : value >> 8 != 0xA5) return r.refused(address, 0, "written without the pattern in the high bits that opens it. Nothing happens");
    follow();
    if (address == kRfcr) r[kRfcr] = value & 0x3FF;
    else if (address == kRtcsr) {
        r[kRtcsr] = (value & 0xFF & ~kFlags) | (r[kRtcsr] & value & kFlags);                        // a flag can only be cleared
        if (value & (kMatchInterrupt | kTooManyInterrupt)) r.refused(kRtcsr, 1, "the program wants an interrupt when memory is refreshed. There is none here");
    } else r[address] = value & 0xFF;
    begin();
}

}  // namespace nue::legacy::dreamcast::system::onchip
