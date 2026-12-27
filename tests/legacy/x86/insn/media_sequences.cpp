// Runs of MMX and of SSE instructions, and code that goes from one unit to the next. Single instructions are in the sweeps; here results become operands.
#include "forms.hpp"
#include "input.hpp"

namespace insn {
namespace {

Case media(Unit unit) {
    Case how;
    how.hold[4] = Hold::Stack;
    how.plant = Plant::Pool;
    how.unit = unit;
    how.flags = 0x8D5;
    how.c1 = 2;
    how.runs = 24;
    if (unit == Unit::Numbers) { how.rule = Rule::Sums; how.d = kAnyLane; }
    return how;
}

Bytes mmx_step(Random& r) {
    static constexpr uint8_t kOpcodes[] = {0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x74, 0x75, 0x76, 0xD1, 0xD2, 0xD3, 0xD5, 0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF,
                                           0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF1, 0xF2, 0xF3, 0xF5, 0xF6, 0xF8, 0xF9, 0xFA, 0xFC, 0xFD, 0xFE, 0x6F};
    const uint8_t op = kOpcodes[r.below(sizeof(kOpcodes))], d = uint8_t(r.below(8) << 3);
    if (r.one_in(12)) return Bytes{0x0F, 0x70, uint8_t(0xC0 | d | r.below(8)), uint8_t(r.word())};                       // pshufw
    if (r.one_in(12)) return Bytes{0x0F, uint8_t(0x71 + r.below(2)), uint8_t(0xC0 | (2 + 2 * r.below(3)) << 3 | r.below(8)), uint8_t(r.below(20))};      // shifts by a constant
    if (r.one_in(8)) return Bytes{0x0F, 0x7F, uint8_t(d | 5)} + word_bytes(kRoom + 8 * r.below(32));
    if (r.one_in(4)) return Bytes{0x0F, op, uint8_t(d | 5)} + word_bytes(kLongs + 8 * r.below(15));
    return Bytes{0x0F, op, uint8_t(0xC0 | d | r.below(8))};
}
Bytes sse_step(Random& r) {
    static constexpr uint8_t kOpcodes[] = {0x58, 0x59, 0x5C, 0x5E, 0x5D, 0x5F, 0x51, 0x54, 0x55, 0x56, 0x57, 0x14, 0x15, 0x28, 0x12, 0x16};
    static constexpr uint8_t kScalar[] = {0x58, 0x59, 0x5C, 0x5E, 0x5D, 0x5F, 0x51, 0x10};
    const uint8_t d = uint8_t(r.below(8) << 3), registers = uint8_t(0xC0 | d | r.below(8));
    const Bytes memory = Bytes{uint8_t(d | 5)} + word_bytes(kFloats + 4 * r.below(28)), aligned = Bytes{uint8_t(d | 5)} + word_bytes(kFloats + 16 * r.below(8));
    switch (r.below(8)) {
    case 0: return Bytes{0xF3, 0x0F, kScalar[r.below(8)], registers};
    case 1: return Bytes{0xF3, 0x0F, kScalar[r.below(8)]} + memory;
    case 2: return Bytes{0x0F, 0xC6, registers, uint8_t(r.word())};                                                       // shufps
    case 3: return Bytes{0x0F, 0xC2, registers, uint8_t(r.below(8))};                                                     // cmpps
    case 4: return r.one_in(2) ? Bytes{0x0F, 0x10} + memory : Bytes{0x0F, 0x11, uint8_t(d | 5)} + word_bytes(kRoom + 4 * r.below(100));      // movups
    case 5: return Bytes{0x0F, kOpcodes[r.below(14)]} + aligned;
    default: return Bytes{0x0F, kOpcodes[r.below(16)], registers};
    }
}

}  // namespace

void add_media_sequences(Forms& forms) {
    for (unsigned n = 0; n < 300; ++n) {
        Random r{9000 + n};
        Bytes code;
        for (unsigned k = 0; k < 3 + n % 6; ++k) code = code + mmx_step(r);
        if (n % 3 == 0) code = code + Bytes{0x0F, 0x77};                  // emms
        forms.add(code, media(Unit::Mmx));
    }
    for (unsigned n = 0; n < 400; ++n) {
        Random r{9500 + n};
        Bytes code;
        for (unsigned k = 0; k < 3 + n % 6; ++k) code = code + sse_step(r);
        forms.add(code, media(Unit::Numbers));
    }
    const Bytes floats = word_bytes(kFloats), more = word_bytes(kFloats + 16), doubles = word_bytes(kDoubles), longs = word_bytes(kLongs), to = word_bytes(kRoom), next = word_bytes(kRoom + 16);
    const auto add = [&](const Bytes& code, Unit unit) { forms.add(code, media(unit)); };
    // MMX, emms, then x87: what games do in every frame
    add(Bytes{0x0F, 0x6F, 0x05} + longs + Bytes{0x0F, 0xFD, 0xC1, 0x0F, 0x7F, 0x05} + to + Bytes{0x0F, 0x77, 0xDD, 0x05} + doubles + Bytes{0xDC, 0xC0, 0xDD, 0x1D} + next, Unit::Mmx);
    // x87 to SSE through memory and back, as float functions return
    add(Bytes{0xD9, 0x05} + floats + Bytes{0xD8, 0x0D} + more + Bytes{0xD9, 0x1D} + to + Bytes{0xF3, 0x0F, 0x10, 0x05} + to + Bytes{0xF3, 0x0F, 0x58, 0xC1, 0xF3, 0x0F, 0x11, 0x05} + next + Bytes{0xD9, 0x05} + next, Unit::Numbers);
    // a conversion with the direction in MXCSR changed around it
    add(Bytes{0x0F, 0xAE, 0x1D} + to + Bytes{0xA1} + to + Bytes{0x0D, 0x00, 0x60, 0x00, 0x00, 0x25, 0xC0, 0xFF, 0x00, 0x00, 0xA3} + next + Bytes{0x0F, 0xAE, 0x15} + next + Bytes{0xF3, 0x0F, 0x2D, 0xC8, 0x0F, 0xAE, 0x15} + to, Unit::Numbers);
    forms.all.back().how.flags = 0x8D5 & ~0x10u;
    // mm and xmm registers in turn
    add(Bytes{0x0F, 0x2D, 0xC1, 0x0F, 0xFE, 0xC2, 0x0F, 0x2A, 0xC0, 0x0F, 0x77}, Unit::Mixed);                              // cvtps2pi paddd cvtpi2ps emms
    add(Bytes{0x0F, 0xD7, 0xC1, 0x0F, 0x50, 0xCA, 0x0F, 0xC4, 0xD8, 0x02, 0x0F, 0xC5, 0xD3, 0x01}, Unit::Mixed);             // pmovmskb movmskps pinsrw pextrw
}

}  // namespace insn
