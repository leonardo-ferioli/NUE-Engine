#include "watchdog.hpp"

namespace nue::legacy::dreamcast::system::onchip {

namespace {
constexpr uint32_t kOn = 1u << 7, kResets = 1u << 6, kManual = 1u << 5, kResetFlag = 1u << 4, kIntervalFlag = 1u << 3;                       // WTCSR
constexpr uint32_t kFlags = kResetFlag | kIntervalFlag;
}  // namespace

void Watchdog::count() {
    Registers& r = registers();
    if (!(r[kWtcsr] & kOn)) return;
    const uint64_t tick = wiring_.now() / period(), value = r[kWtcnt] + (tick - since_);
    since_ = tick;
    r[kWtcnt] = uint32_t(value & 0xFF);
    if (value <= 0xFF) return;
    if (!(r[kWtcsr] & kResets)) { r[kWtcsr] |= kIntervalFlag; return; }
    r[kWtcsr] |= kResetFlag;
    if (wiring_.watchdog_reset) wiring_.watchdog_reset(r[kWtcsr] & kManual);
    else r.refused(kWtcsr, 1, "the watchdog ran out, and nobody resets the console (OnChip::on_watchdog_reset). The program goes on");
}

void Watchdog::announce() {
    const uint32_t c = registers()[kWtcsr];
    // The flag of the interval timer stays up until it is cleared, and nothing more happens before that.
    if ((c & kOn) && (c & kResets || !(c & kIntervalFlag))) clock().at(over_, (since_ + 0x100 - registers()[kWtcnt]) * period());
    else clock().cancel(over_);
    wiring_.line(kWatchdog, c & kIntervalFlag);
}

uint32_t Watchdog::look(uint32_t address, bool taken) {
    if (!taken) return 0;                                          // both are written with 16 bits at once, or not at all: half of one never has the pattern
    follow();
    return registers()[address];
}

void Watchdog::write(uint32_t address, uint32_t value) {
    Registers& r = registers();
    if (value >> 8 != (address == kWtcnt ? 0x5Au : 0xA5u)) return r.refused(address, 0, "written without the pattern in the high byte that opens it. Nothing happens");
    count();
    if (address == kWtcnt) r[kWtcnt] = value & 0xFF;
    else r[kWtcsr] = (value & 0xFF & ~kFlags) | (r[kWtcsr] & value & kFlags);                             // a flag can only be cleared
    begin();
    announce();
}

void Watchdog::reset() {
    begin();
    announce();
}

}  // namespace nue::legacy::dreamcast::system::onchip
