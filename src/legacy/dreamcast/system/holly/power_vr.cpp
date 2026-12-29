#include "power_vr.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

PowerVr::PowerVr(Wiring& wiring)
    : wiring_(wiring), flow_(wiring.bus, wiring.settings.piece, [this](uint32_t at, uint32_t bytes) { return move(at, bytes); }, [this] { end(); }) {}

void PowerVr::enable(uint32_t value) {
    wiring_.registers[kPdEn] = value & 1;
    if ((value & 1) || !flow_.busy()) return;                      // switched off in the middle: what moved is there, and there is no end
    flow_.stop();
    over();
}

void PowerVr::start(uint32_t value) {
    Registers& r = wiring_.registers;
    if (!(value & 1) || flow_.busy()) return;
    if (!(r[kPdEn] & 1)) return r.refused(kPdSt, 0, "SB_PDEN is 0");
    if (r[kPdtSel] & 1) return r.refused(kPdSt, 1, "SB_PDTSEL leaves the start to an event (SB_PDTNRM, SB_PDTEXT)");
    begin();
}

void PowerVr::event() {
    const Registers& r = wiring_.registers;
    if ((r[kPdtSel] & 1) && (r[kPdEn] & 1) && !flow_.busy()) begin();
}

void PowerVr::begin() {
    Registers& r = wiring_.registers;
    memory_ = r[kPdStar];
    chip_ = r[kPdStap];
    to_memory_ = r[kPdDir] & 1;
    const uint32_t wanted = r[kPdLen] ? r[kPdLen] : 0x01000000u, allowed = in_main_memory(memory_) ? room(r[kPdApro], memory_) : 0;
    if (!allowed) {
        r[kPdEn] = 0;
        return wiring_.bus.raise(kErrorPvrAddress);
    }
    too_long_ = wanted > allowed;
    r[kPdSt] = 1;
    flow_.start(std::min(wanted, allowed), wiring_.settings.rates.power_vr);
    count(0);
}

uint32_t PowerVr::move(uint32_t at, uint32_t bytes) {
    if (to_memory_) carry(wiring_.bus, chip_ + at, memory_ + at, bytes);
    else carry(wiring_.bus, memory_ + at, chip_ + at, bytes);
    return bytes;
}

void PowerVr::show() {
    if (flow_.busy()) count(flow_.moved());
}

void PowerVr::count(uint32_t moved) {
    Registers& r = wiring_.registers;
    r[kPdStapd] = chip_ + moved;
    r[kPdStard] = memory_ + moved;
    r[kPdLend] = flow_.bytes() - moved;
}

// No more moves. What came to memory may be a program. The registers that the program set stay as they are: the same transfer can be started again.
void PowerVr::over() {
    const uint32_t moved = flow_.moved();
    count(moved);
    wiring_.registers[kPdSt] = 0;
    if (to_memory_ && moved) wiring_.bus.wrote_code(memory_, moved);
}

void PowerVr::end() {
    over();
    if (too_long_) wiring_.registers[kPdEn] = 0;
    wiring_.bus.raise(too_long_ ? unsigned(kErrorPvrOverrun) : unsigned(kPvrDmaDone));
}

}  // namespace nue::legacy::dreamcast::system::holly
