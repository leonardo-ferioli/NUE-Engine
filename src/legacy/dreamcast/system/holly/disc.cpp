#include "disc.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

Disc::Disc(Wiring& wiring)
    : wiring_(wiring), flow_(wiring.bus, wiring.settings.piece, [this](uint32_t at, uint32_t bytes) { return move(at, bytes); }, [this] { end(); }) {}

void Disc::enable(uint32_t value) {
    Registers& r = wiring_.registers;
    r[kGdEn] = value & 1;
    if ((value & 1) || !flow_.busy()) return;                      // switched off in the middle: what came is there, and there is no end
    flow_.stop();
    over();
}

void Disc::start(uint32_t value) {
    Registers& r = wiring_.registers;
    if (!(value & 1) || flow_.busy()) return;
    if (!(r[kGdEn] & 1)) return r.refused(kGdSt, 0, "SB_GDEN is 0");
    if (!(r[kGdDir] & 1)) return r.refused(kGdSt, 1, "SB_GDDIR asks for a transfer to the drive, which takes none");
    if (!wiring_.gd) return r.refused(kGdSt, 2, "there is no disc drive (Holly::set_gd)");
    to_ = r[kGdStar];
    const uint32_t wanted = r[kGdLen] ? r[kGdLen] : 0x02000000u, allowed = room(r[kGdApro], to_);
    if (!allowed) {
        r[kGdEn] = 0;
        return wiring_.bus.raise(kErrorG1);
    }
    too_long_ = wanted > allowed;
    r[kGdSt] = 1;
    count(0);
    flow_.start(std::min(wanted, allowed), wiring_.settings.rates.disc);
}

uint32_t Disc::move(uint32_t at, uint32_t bytes) {
    if (!wiring_.gd) return 0;
    if (uint8_t* there = wiring_.bus.memory(to_ + at, bytes)) return wiring_.gd->dma_read(there, bytes);
    uint8_t part[2048];                                            // across the end of main memory
    uint32_t done = 0;
    while (done < bytes) {
        const uint32_t asked = std::min<uint32_t>(bytes - done, sizeof part), given = std::min(wiring_.gd->dma_read(part, asked), asked);
        if (given) wiring_.bus.write_block(to_ + at + done, part, given);
        done += given;
        if (given < asked) break;
    }
    return done;
}

void Disc::show() {
    if (flow_.busy()) count(flow_.moved());
}

void Disc::count(uint32_t moved) {
    wiring_.registers[kGdStard] = to_ + moved;
    wiring_.registers[kGdLend] = moved;
}

// No more comes: what is in memory may be a program.
void Disc::over() {
    count(flow_.moved());
    wiring_.registers[kGdSt] = 0;
    if (flow_.moved()) wiring_.bus.wrote_code(to_, flow_.moved());
}

void Disc::end() {
    over();
    if (too_long_) wiring_.registers[kGdEn] = 0;
    wiring_.bus.raise(too_long_ ? unsigned(kErrorG1Overrun) : unsigned(kGdDmaDone));
}

}  // namespace nue::legacy::dreamcast::system::holly
