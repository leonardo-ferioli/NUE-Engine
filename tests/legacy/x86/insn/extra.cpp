#include "forms.hpp"

namespace insn {
namespace {

void add_integer(Forms& forms) {
    // lea with 16-bit addresses: every r/m and every size of distance, into 32 and 16 bits. Memory below 64 KiB is not to be had on the host, so it is the only one.
    for (unsigned mod = 0; mod < 3; ++mod)
        for (unsigned rm = 0; rm < 8; ++rm) {
            Bytes b{0x67, 0x8D, uint8_t(mod << 6 | ((rm + 3) & 7) << 3 | rm)};
            if (mod == 1) b.push_back(uint8_t(rm & 1 ? 0x85 : 0x12));
            if (mod == 2 || (mod == 0 && rm == 6)) { b.push_back(0x34); b.push_back(uint8_t(rm & 1 ? 0xF2 : 0x12)); }
            forms.add(b);
            forms.add(Bytes{0x66} + b);
        }
    // Prefixes that say nothing new, once and twice, and the longest instruction there is.
    for (const Bytes& prefix : {Bytes{0x2E}, Bytes{0x36}, Bytes{0x3E}, Bytes{0x26}, Bytes{0xF2}, Bytes{0xF3}, Bytes{0x3E, 0x3E}, Bytes{0x36, 0xF3, 0x3E}}) {
        forms.add(prefix + Bytes{0x8B, 0x43, 0x08});
        forms.add(prefix + Bytes{0x29, 0xC1});
        if (prefix[0] == 0x2E) continue;                                  // nothing is written through cs
        forms.add(prefix + Bytes{0x01, 0x4C, 0x24, 0x04});
        forms.add(prefix + Bytes{0x88, 0x1D} + word_bytes(kRoom + 0x20));
    }
    for (const uint8_t by : {0x0A, 0x00, 0x01, 0x10, 0x07, 0xFF}) { forms.add({0xD4, by}); forms.add({0xD5, by}); }      // aam and aad, by 10 and by others
    forms.add({0x66, 0x88, 0xC1});
    forms.add({0x66, 0x66, 0x01, 0xC1});
    forms.add({0x66, 0x90});
    forms.add({0x36, 0x36, 0x36, 0x36, 0x66, 0x81, 0x84, 0x8B, 0x10, 0x00, 0x00, 0x00, 0x34, 0x12});           // add word ss:[ebx + ecx * 4 + 16], 0x1234
    // fs: with an address, with registers, at each size
    forms.add(Bytes{0x64, 0xA1} + word_bytes(0x10));
    forms.add(Bytes{0x64, 0xA3} + word_bytes(0));
    forms.add(Bytes{0x64, 0xA0} + word_bytes(0x24));
    forms.add(Bytes{0x64, 0x8B, 0x0D} + word_bytes(0));
    forms.add(Bytes{0x64, 0x89, 0x25} + word_bytes(0));
    forms.add(Bytes{0x64, 0xFF, 0x35} + word_bytes(0));
    forms.add(Bytes{0x64, 0x8F, 0x05} + word_bytes(0));
    forms.add(Bytes{0x64, 0x0F, 0xB6, 0x05} + word_bytes(0x24));
    forms.add({0x64, 0x8B, 0x43, 0x08});
    forms.add({0x64, 0x01, 0x4C, 0x90, 0x04});                              // fs:[eax + edx * 4 + 4]
    forms.add({0x64, 0x66, 0xFF, 0x06});
    forms.add({0x64, 0xF6, 0x03, 0x02});
    forms.add({0x64, 0x8D, 0x43, 0x08});                                    // lea knows no segment
}

void add_strings(Forms& forms) {
    static constexpr uint8_t kOpcodes[] = {0xA4, 0xA5, 0xA6, 0xA7, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF};
    for (const Bytes& prefix : {Bytes{0xF3}, Bytes{0xF2}, Bytes{0x3E}, Bytes{0xF2, 0xF3}, Bytes{0xF3, 0xF2}})
        for (const uint8_t op : kOpcodes) {
            forms.add(prefix + Bytes{op});
            if (op & 1) forms.add(Bytes{0x66} + prefix + Bytes{op});
        }
    for (const Bytes& b : {Bytes{0x64, 0xAC}, Bytes{0x64, 0xAD}, Bytes{0x64, 0x66, 0xAD}, Bytes{0x64, 0xF3, 0xAD}}) forms.add(b);
}

void add_x87(Forms& forms) {
    // The images with mm and xmm registers in them.
    for (const Bytes& b : {Bytes{0x0F, 0xAE, 0x03}, Bytes{0x0F, 0xAE, 0x4C, 0x24, 0x10}, Bytes{0xDD, 0x33}, Bytes{0xD9, 0x33}, Bytes{0x66, 0xDD, 0x33}, Bytes{0xDB, 0xE3}, Bytes{0xDF, 0xE0}}) {
        Case how;
        if (!describe(decode(b), how)) continue;
        how.unit = Unit::Mixed;
        forms.add(b, how);
    }
    // What does not wait for an exception that is pending.
    for (const Bytes& b : {Bytes{0xDF, 0xE0}, Bytes{0xD9, 0x7B, 0x04}, Bytes{0xDB, 0xE2}, Bytes{0xDB, 0xE3}, Bytes{0xDD, 0x7B, 0x04}}) {
        Case how;
        if (!describe(decode(b), how)) continue;
        how.unit = Unit::Pending;
        forms.add(b, how);
    }
    for (const Bytes& b : {Bytes{0x64, 0xD9, 0x43, 0x10}, Bytes{0x64, 0xDD, 0x5B, 0x10}, Bytes{0x3E, 0xDC, 0x4B, 0x10}, Bytes{0x66, 0xD9, 0xC1}, Bytes{0xF2, 0xDE, 0xC1}}) forms.add(b);
}

void add_media(Forms& forms) {
    for (const Bytes& b : {Bytes{0x64, 0x0F, 0x6F, 0x43, 0x08}, Bytes{0x64, 0x0F, 0x7F, 0x43, 0x08}, Bytes{0x3E, 0x0F, 0xFD, 0x43, 0x08}, Bytes{0x64, 0xF3, 0x0F, 0x10, 0x43, 0x08}, Bytes{0x64, 0x0F, 0x10, 0x43, 0x08},
                           Bytes{0x2E, 0x0F, 0x58, 0x43, 0x10}, Bytes{0x3E, 0x0F, 0xF7, 0xCA}})
        forms.add(b);
    if (forms.suite != Suite::Sse) return;
    // Moves and logic with bits that are no floats.
    for (const uint8_t op : {0x10, 0x28, 0x14, 0x15, 0x12, 0x16, 0x54, 0x55, 0x56, 0x57, 0x50, 0x2A}) {
        const Bytes b{0x0F, op, 0xD9};
        Case how;
        if (suite_of(decode(b)) != Suite::Sse || !describe(decode(b), how)) continue;
        how.unit = Unit::SseInteger;
        forms.add(b, how);
    }
}

}  // namespace

void add_extra(Forms& forms) {
    switch (forms.suite) {
    case Suite::Integer: return add_integer(forms);
    case Suite::String: return add_strings(forms);
    case Suite::X87: return add_x87(forms);
    case Suite::Mmx: case Suite::Sse: return add_media(forms);
    default: return;
    }
}

}  // namespace insn
