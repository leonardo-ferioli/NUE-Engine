// The parts of the data memory that are more than memory: the window of unit 0 on the registers of unit 1, and the length of the graphics packets that XGKICK sends from it.
#include "nue_legacy/ps2/vu/operations.hpp"

namespace nue::legacy::ps2::vu {

// The control registers have the numbers of cfc2 (mips/emit/vu0.cpp), 16 up; 23, which is reserved there, is P in unit 1.
uint32_t read_window(const VuRegisters& r, uint32_t lane) {
    const uint32_t n = (lane >> 2) - 32;
    if (lane < 128) return r.vf[lane >> 2].u32[lane & 3];
    if (lane & 3) return 0;
    if (n < 16) return r.vi[n];
    switch (n) {
    case 16: return r.status;
    case 17: return r.mac;
    case 18: return r.clip;
    case 20: return r.r & numbers::kFraction;
    case 21: return r.i.u32;
    case 22: return r.q.u32;
    case 23: return r.p.u32;
    default: return 0;
    }
}

void write_window(VuRegisters& r, uint32_t lane, uint32_t v) {
    const uint32_t n = (lane >> 2) - 32;
    if (lane < 128) {
        if (lane >= 4) r.vf[lane >> 2].u32[lane & 3] = v;
        return;
    }
    if (lane & 3) return;
    if (n < 16) return set_vi(r, n, v);
    switch (n) {
    case 16: r.status = (r.status & ~numbers::kStatusSticky) | (v & numbers::kStatusSticky); return;           // as ctc2: the others are read only
    case 18: r.clip = v & 0xFFFFFF; return;
    case 20: r.r = numbers::random_from(v); return;
    case 21: r.i.u32 = v; return;
    case 22: r.q.u32 = v; return;
    case 23: r.p.u32 = v; return;
    default: return;
    }
}

// A tag: bits 0 to 14 how often, 15 the last one, 58 and 59 the form of the data, 60 to 63 how many registers (0 is 16).
uint32_t packet_quadwords(const DataMemory& m, uint32_t quadword) {
    uint32_t length = 0;
    while (length < m.quadwords) {
        uint64_t tag = 0;
        std::memcpy(&tag, m.bytes + size_t((quadword + length) & (m.quadwords - 1)) * 16, 8);
        const uint32_t times = uint32_t(tag & 0x7FFF), form = uint32_t(tag >> 58 & 3), named = uint32_t(tag >> 60), registers = named ? named : 16;
        ++length;
        if (form == 0) length += times * registers;                                   // PACKED: a quadword for each register
        else if (form == 1) length += (times * registers + 1) / 2;                    // REGLIST: half of one
        else length += times;                                                         // IMAGE
        if (tag & 0x8000) return length < m.quadwords ? length : m.quadwords;
    }
    return m.quadwords;
}

}  // namespace nue::legacy::ps2::vu
