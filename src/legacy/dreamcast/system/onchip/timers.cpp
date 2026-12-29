#include "timers.hpp"

namespace nue::legacy::dreamcast::system::onchip {

namespace {
constexpr uint32_t kClockBits = 7, kInterrupt = 1u << 5, kCapture = 3u << 6, kUnderflow = 1u << 8, kCaptured = 1u << 9;                       // TCR
constexpr uint32_t kFlags = kUnderflow | kCaptured;
constexpr uint32_t reload(unsigned n) { return kTcor0 + n * kTimerStep; }
constexpr uint32_t counter(unsigned n) { return kTcnt0 + n * kTimerStep; }
constexpr uint32_t control(unsigned n) { return kTcr0 + n * kTimerStep; }
}  // namespace

Timers::Timers(Wiring& wiring) : Block(wiring), timers_{Timer(*this, 0), Timer(*this, 1), Timer(*this, 2)} {}
Timers::~Timers() { for (Timer& t : timers_) clock().cancel(t.underflow); }

uint64_t Timers::period(unsigned n) const {
    constexpr uint16_t kDividers[8] = {4, 16, 64, 256, 1024, 0, 0, 0};                        // 5 does not exist, 6 is the clock of the RTC, 7 a pin: neither comes on this console
    return kPeripheral * kDividers[registers()[control(n)] & kClockBits];
}

// One divider serves all three and never stops: a count comes when guest time passes a multiple of the period, whenever the timer was started.
void Timers::begin(unsigned n) {
    if (const uint64_t each = period(n)) timers_[n].since = wiring_.now() / each;
}

void Timers::count(unsigned n) {
    const uint64_t each = period(n);
    if (!runs(n) || !each) return;
    Registers& r = registers();
    const uint64_t tick = wiring_.now() / each, passed = tick - timers_[n].since, value = r[counter(n)];
    timers_[n].since = tick;
    if (passed <= value) { r[counter(n)] = uint32_t(value - passed); return; }
    // Through zero, and then as often as it fits: the count after 0 is the one of TCOR.
    const uint64_t round = uint64_t(r[reload(n)]) + 1;
    r[counter(n)] = uint32_t(round - 1 - (passed - value - 1) % round);
    r[control(n)] |= kUnderflow;
}

void Timers::announce(unsigned n) {
    Registers& r = registers();
    Timer& t = timers_[n];
    const uint32_t c = r[control(n)];
    const uint64_t each = period(n);
    if (runs(n) && each && (c & (kInterrupt | kUnderflow)) == kInterrupt) clock().at(t.underflow, (t.since + r[counter(n)] + 1) * each);
    else clock().cancel(t.underflow);
    wiring_.line(kTimer0 + n, (c & (kInterrupt | kUnderflow)) == (kInterrupt | kUnderflow));
}

void Timers::follow(unsigned n) {
    count(n);
    announce(n);
}

uint32_t Timers::look(uint32_t address, bool) {
    if (address >= kTcor0) follow((address - kTcor0) / kTimerStep);
    return registers()[address];
}

void Timers::write(uint32_t address, uint32_t value) {
    Registers& r = registers();
    if (address == kTstr) {
        for (unsigned n = 0; n < 3; ++n) count(n);
        const uint32_t before = r[kTstr];
        r[kTstr] = value;
        for (unsigned n = 0; n < 3; ++n) {
            if (value & ~before & 1u << n) begin(n);
            announce(n);
        }
        return;
    }
    const unsigned n = (address - kTcor0) / kTimerStep;
    count(n);
    if (address == control(n)) {
        r[address] = (value & ~kFlags) | (r[address] & value & kFlags);                                 // a flag can only be cleared
        begin(n);
        if ((value & kClockBits) > 4) r.refused(address, 0, "the timer shall count a clock that this console does not have. It stands");
        if (value & kCapture) r.refused(address, 1, "the timer shall keep its value when a pin changes. Nothing is connected to that pin");
    } else r[address] = value;
    announce(n);
}

void Timers::reset() {
    for (unsigned n = 0; n < 3; ++n) {
        begin(n);
        announce(n);
    }
}

}  // namespace nue::legacy::dreamcast::system::onchip
