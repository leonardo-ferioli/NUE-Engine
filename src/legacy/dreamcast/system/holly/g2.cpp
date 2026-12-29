#include "g2.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

namespace {

constexpr uint32_t kByEvent = 2, kMaySuspend = 4;                  // bits of the register that chooses the trigger. Bit 0 lets a pin of the device say when; here a device is always ready

// Main memory, or video memory: a program may send its pictures over the expansion port.
bool is_memory(uint32_t address) { return in_main_memory(address) || address >> 26 == 1; }
// Sound memory and the expansion port are in the first area, the rest of the expansion port in the sixth.
bool is_on_g2(uint32_t address) { return address >> 26 == 0 || address >> 26 == 5; }

}  // namespace

G2Channel::G2Channel(Wiring& wiring, unsigned index)
    : wiring_(wiring), index_(index), flow_(wiring.bus, wiring.settings.piece, [this](uint32_t at, uint32_t bytes) { return move(at, bytes); }, [this] { end(); }) {}

void G2Channel::write(uint32_t address, uint32_t value) {
    Registers& r = wiring_.registers;
    switch (address - index_ * kG2Step) {
        case kAdtSel:
            r[address] = value & 7;
            if (!(value & kMaySuspend) && flow_.held()) flow_.go_on();
            break;
        case kAdEn:
            r[address] = value & 1;
            if ((value & 1) || !flow_.busy()) break;               // switched off in the middle: what moved is there, and there is no end
            flow_.stop();
            over();
            break;
        case kAdSt:
            if (!(value & 1) || flow_.busy()) break;
            if (!(reg(kAdEn) & 1)) return r.refused(address, 0, "the channel is not switched on");
            if (reg(kAdtSel) & kByEvent) return r.refused(address, 1, "the channel waits for an event (SB_G2DTNRM, SB_G2DTEXT)");
            begin();
            break;
        case kAdSusp:
            r[address] = value & 1;
            if (!(reg(kAdtSel) & kMaySuspend)) break;
            if (value & 1) flow_.pause();
            else if (flow_.held()) flow_.go_on();
            break;
        default: break;
    }
}

uint32_t G2Channel::suspended() const {
    const bool at_rest = !flow_.busy() || flow_.held();
    return ((reg(kAdtSel) & kMaySuspend) && at_rest ? 0x10u : 0u) | 0x20u;                 // bit 5: the device wants data
}

void G2Channel::event() {
    if ((reg(kAdtSel) & kByEvent) && (reg(kAdEn) & 1) && !flow_.busy()) begin();
}

void G2Channel::begin() {
    memory_ = reg(kAdStar);
    device_ = reg(kAdStag);
    to_memory_ = reg(kAdDir) & 1;
    const uint32_t wanted = reg(kAdLen) & 0x01FFFFE0u ? reg(kAdLen) & 0x01FFFFE0u : 0x02000000u;
    const uint32_t allowed = !is_memory(memory_) || !is_on_g2(device_) ? 0 : in_main_memory(memory_) ? room(wiring_.registers[kG2Apro], memory_) : wanted;
    if (!allowed) {
        reg(kAdEn) = 0;
        return wiring_.bus.raise(kErrorG2 + index_);
    }
    too_long_ = wanted > allowed;
    reg(kAdSt) = 1;
    flow_.start(std::min(wanted, allowed), index_ ? wiring_.settings.rates.expansion : wiring_.settings.rates.sound);
    count(0);
    if ((reg(kAdtSel) & kMaySuspend) && (reg(kAdSusp) & 1)) flow_.pause();
}

uint32_t G2Channel::move(uint32_t at, uint32_t bytes) {
    const uint32_t device = device_ >> 26 ? device_ + at : (device_ + at) & 0x01FFFFFFu;     // the first area repeats after 32 MiB
    if (to_memory_) carry(wiring_.bus, device, memory_ + at, bytes);
    else carry(wiring_.bus, memory_ + at, device, bytes);
    return bytes;
}

void G2Channel::show() {
    if (flow_.busy()) count(flow_.moved());
}

void G2Channel::count(uint32_t moved) {
    Registers& r = wiring_.registers;
    const uint32_t first = kAdStagd + index_ * kG2CounterStep;
    r[first] = device_ + moved;
    r[first + 4] = memory_ + moved;
    r[first + 8] = flow_.bytes() - moved;
}

// No more moves. What came to main memory may be a program.
void G2Channel::over() {
    const uint32_t moved = flow_.moved();
    count(moved);
    reg(kAdSt) = 0;
    if (to_memory_ && moved && in_main_memory(memory_)) wiring_.bus.wrote_code(memory_, moved);
}

void G2Channel::end() {
    over();
    if (too_long_) {
        reg(kAdEn) = 0;
        return wiring_.bus.raise(kErrorG2Overrun + index_);
    }
    reg(kAdStag) = (device_ + flow_.bytes()) & 0x1FFFFFE0u;        // it stands ready to go on behind what it moved, with a new length
    reg(kAdStar) = (memory_ + flow_.bytes()) & 0x1FFFFFE0u;
    if (reg(kAdLen) >> 31) reg(kAdEn) = 0;
    reg(kAdLen) = 0;
    wiring_.bus.raise(kAicaDmaDone + index_);
}

}  // namespace nue::legacy::dreamcast::system::holly
