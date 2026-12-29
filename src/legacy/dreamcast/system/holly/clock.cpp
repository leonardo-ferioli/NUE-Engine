// Three registers with 16 bits each: the high half of the seconds, the low one, and bit 0 of the third opens them for writing. Programs read both halves until two readings agree, since the low one may overflow in
// between; and they set the low half first, because the high one closes the lock again.
#include "nue_legacy/dreamcast/system/holly_clock.hpp"

#include "nue/core.h"

#include <ctime>

namespace nue::legacy::dreamcast::system {

namespace {

// Days from 1970-01-01 to a date of the Gregorian calendar. A year begins in March here, so that the day that some have comes last.
int64_t days(int64_t year, int month, int day) {
    if (month < 3) --year;
    const int64_t era = (year >= 0 ? year : year - 399) / 400, of_era = year - era * 400;
    const int64_t of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + of_era * 365 + of_era / 4 - of_era / 100 + of_year - 719468;
}

}  // namespace

uint32_t SoundChipClock::host_time() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &now) != 0) return kFrom1950To1970;
#else
    if (!localtime_r(&now, &local)) return kFrom1950To1970;
#endif
    const int64_t unix_time = days(int64_t(local.tm_year) + 1900, local.tm_mon + 1, local.tm_mday) * 86400 + local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    return uint32_t(unix_time + kFrom1950To1970);
}

SoundChipClock::SoundChipClock(machine::Bus& bus, uint32_t seconds) : bus_(bus), base_(seconds), since_(bus.now()) {}

uint32_t SoundChipClock::seconds() { return base_ + uint32_t((bus_.now() - since_) / kClock); }

void SoundChipClock::set(uint32_t seconds) {
    base_ = seconds;
    since_ = bus_.now();
}

uint64_t SoundChipClock::read(uint32_t address, unsigned bytes) {
    uint32_t value = 0;
    switch (address & 0xC) {
        case 0x0: value = seconds() >> 16; break;
        case 0x4: value = seconds() & 0xFFFF; break;
        default: break;                                            // the lock can only be written
    }
    value >>= 8 * (address & 3);
    return bytes >= 4 ? value : value & ((1u << 8 * bytes) - 1);
}

void SoundChipClock::write(uint32_t address, uint64_t value, unsigned bytes) {
    (void)bytes;
    const uint32_t half = uint32_t(value) & 0xFFFF;
    if ((address & 0xC) == 0x8) {
        open_ = value & 1;
        return;
    }
    if (!open_) {
        if (!told_) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program sets the clock while it is locked: nothing happens");
        told_ = true;
        return;
    }
    if (address & 4) {
        set((seconds() & 0xFFFF0000u) | half);                     // and a new second begins
        return;
    }
    // The high half: the second that is running goes on.
    base_ = (seconds() & 0xFFFFu) | half << 16;
    since_ = bus_.now() - (bus_.now() - since_) % kClock;
    open_ = false;
}

}  // namespace nue::legacy::dreamcast::system
