// PTIMER: the time the game reads, and one alarm.
#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

enum : uint32_t { kNumerator = 0x200, kDenominator = 0x210, kTimeLow = 0x400, kTimeHigh = 0x410, kAlarm = 0x420 };
constexpr Known kKnown[] = {{0x100}, {0x140}, {kNumerator}, {kDenominator}, {kTimeLow}, {kTimeHigh}, {kAlarm}};
constexpr uint64_t kLowTicks = 1ull << 27;                          // the low register holds this many: its lowest 5 bits are always 0
constexpr uint64_t kAllTicks = 1ull << 56;
constexpr uint64_t kSecond = 1000000000ull;

uint64_t ratio(uint64_t value, uint64_t by, uint64_t over) { return value / over * by + value % over * by / over; }

}  // namespace

// ---- the clock

uint64_t Timer::ticks() const {
    const uint64_t ns = chip_.host.now() - base_ns_, clock = core_clock(chip_);
    const uint64_t cycles = ns / kSecond * clock + ns % kSecond * clock / kSecond;
    const uint32_t numerator = chip_.ptimer.get(kNumerator), denominator = chip_.ptimer.get(kDenominator);
    return (base_ticks_ + ratio(cycles, denominator ? denominator : 1, numerator ? numerator : 1)) % kAllTicks;
}

void Timer::set_ticks_only(uint64_t ticks) {
    base_ticks_ = ticks;
    base_ns_ = chip_.host.now();
}

void Timer::set_ticks(uint64_t ticks) {
    set_ticks_only(ticks % kAllTicks);
    if (alarm_set_) set_alarm(chip_.ptimer.get(kAlarm));
}

// The alarm is compared with the low register only, so it comes again every 2^27 ticks: some seconds.
void Timer::set_alarm(uint32_t value) {
    const uint64_t now = ticks();
    alarm_at_ = now - now % kLowTicks + (value >> 5);
    if (alarm_at_ <= now) alarm_at_ += kLowTicks;
    alarm_set_ = true;
    schedule();
}

void Timer::check() {
    if (!alarm_set_) return;
    const uint64_t now = ticks();
    if (now < alarm_at_) return;
    alarm_at_ += (now - alarm_at_) / kLowTicks * kLowTicks + kLowTicks;
    chip_.raise(chip_.ptimer, 1);
}

void Timer::schedule() {
    ++serial_;
    if (!alarm_set_ || !(chip_.ptimer.get(0x140) & 1)) return;
    const uint64_t now = ticks();
    const double numerator = chip_.ptimer.get(kNumerator), denominator = chip_.ptimer.get(kDenominator);
    const double left = now < alarm_at_ ? double(alarm_at_ - now) : 0;
    const double ns = left * (numerator ? numerator : 1) / (denominator ? denominator : 1) * 1e9 / core_clock(chip_);
    chip_.later(chip_.host.now() + uint64_t(ns < 1e18 ? ns : 1e18) + 1, [this, serial = serial_] {
        if (serial != serial_) return;
        check();
        schedule();
    });
}

// ---- the registers

uint32_t ptimer_read(Chip& chip, uint32_t offset) {
    switch (offset) {
        case 0x100: chip.timer.check(); break;
        case kTimeLow: return uint32_t(chip.timer.ticks() << 5);
        case kTimeHigh: return uint32_t(chip.timer.ticks() >> 27);
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x9000 + offset, false, 0);
    return chip.ptimer.get(offset);
}

void ptimer_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (offset) {
        case 0x100: chip.ptimer.drop(0x100, value); return chip.update_line();
        case 0x140: chip.timer.check(); chip.ptimer.set(0x140, value); chip.timer.schedule(); return chip.update_line();
        case kNumerator: case kDenominator: chip.timer.keep(); chip.ptimer.set(offset, value); return chip.timer.schedule();
        case kTimeLow: return chip.timer.set_ticks((chip.timer.ticks() & ~(kLowTicks - 1)) | value >> 5);
        case kTimeHigh: return chip.timer.set_ticks((chip.timer.ticks() & (kLowTicks - 1)) | uint64_t(value & 0x1FFFFFFF) << 27);
        case kAlarm: chip.timer.check(); chip.ptimer.set(kAlarm, value); return chip.timer.set_alarm(value);
        default: break;
    }
    chip.unknowns.access(0x9000 + offset, true, value);
    chip.ptimer.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
