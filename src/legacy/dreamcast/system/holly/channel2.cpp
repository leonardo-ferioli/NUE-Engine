#include "channel2.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

Channel2::Channel2(Wiring& wiring)
    : wiring_(wiring), flow_(wiring.bus, wiring.settings.piece, [this](uint32_t at, uint32_t bytes) { return move(at, bytes); }, [this] { end(); }) {}

void Channel2::start(uint32_t value) {
    Registers& r = wiring_.registers;
    if (!(value & 1)) {                                            // a program that leaves stops it like this
        if (!flow_.busy()) return;
        flow_.stop();
        show();
        r[kC2dSt] = 0;
        return;
    }
    if (flow_.busy()) return;
    if (!wiring_.channel2) return r.refused(kC2dSt, 0, "nobody has channel 2 of the processor's DMA controller (Holly::set_channel2)");
    if (!wiring_.channel2->open()) return r.refused(kC2dSt, 1, "channel 2 of the processor's DMA controller is not switched on, or DMAOR is not 0x8201");
    from_ = physical(wiring_.channel2->source()) & ~31u;
    to_ = r[kC2dStat];
    texture_ = to_ >> 24 & 1;
    frame_order_ = r[to_ >> 25 & 1 ? kLmMode1 : kLmMode0] & 1;
    r[kC2dSt] = 1;
    flow_.start(r[kC2dLen] ? r[kC2dLen] : 0x01000000u, wiring_.settings.rates.channel2);
}

uint32_t Channel2::move(uint32_t at, uint32_t bytes) {
    if (!texture_) {                                               // polygons, or the picture converter from bit 23 on: one door for all of it
        carry(wiring_.bus, from_ + at, 0x10000000u | (to_ & 0x00800000u), bytes, true);
        return bytes;
    }
    for (uint32_t done = 0; done < bytes;) {                       // video memory, 8 MiB that repeat
        const uint32_t offset = (to_ + at + done) & 0x00FFFFFFu, count = std::min(bytes - done, kVideoRamBytes - offset % kVideoRamBytes);
        carry(wiring_.bus, from_ + at + done, (frame_order_ ? 0x05000000u : 0x04000000u) | offset, count);
        done += count;
    }
    return bytes;
}

void Channel2::show() {
    if (!flow_.busy()) return;
    Registers& r = wiring_.registers;
    const uint32_t moved = flow_.moved();
    r[kC2dLen] = (flow_.bytes() - moved) & 0x00FFFFFFu;
    if (texture_) r[kC2dStat] = (to_ & 0xFF000000u) | ((to_ + moved) & 0x00FFFFFFu);
}

void Channel2::end() {
    Registers& r = wiring_.registers;
    r[kC2dSt] = 0;
    r[kC2dLen] = 0;
    if (texture_) r[kC2dStat] = (to_ & 0xFF000000u) | ((to_ + flow_.bytes()) & 0x00FFFFFFu);
    if (wiring_.channel2) wiring_.channel2->finished(flow_.bytes());
    wiring_.bus.raise(kCh2DmaDone);
}

}  // namespace nue::legacy::dreamcast::system::holly
