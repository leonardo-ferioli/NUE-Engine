// A cartridge image of a Game Boy Advance as a program for the recompiler: flat at 0x08000000, with one entry. What the recompiler cannot see by itself is said here.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace roms {

inline constexpr uint32_t kRom = 0x08000000, kHeaderBytes = 0xC0;

// Words that the decoder refuses and the ARM7TDMI runs, and that test images have on purpose: a block transfer of no registers, and a comparison with 15 in the unused field
// for rd. In generated code they are a stop; run.cpp does what the processor does and goes on behind them, so what lies there has to be a function.
inline bool block_of_nothing(uint32_t w) { return (w & 0xFE00FFFF) == 0xE8000000; }
inline bool comparison_with_pc(uint32_t w) { return (w & 0xFD90F000) == 0xE110F000; }
inline bool thumb_block_of_nothing(uint32_t h) { return (h & 0xFFFFF0FF) == 0xC000; }
inline constexpr uint32_t kLoads = 1u << 20, kThumbLoads = 1u << 11;

inline nue::legacy::arm::Program program_of(const std::string& name, std::vector<uint8_t> image) {
    using namespace nue::legacy::arm;
    std::set<uint32_t> functions;
    const auto word = [&](uint32_t at) { uint32_t w = 0; if (at + 4 <= image.size()) std::memcpy(&w, image.data() + at, 4); return w; };
    const auto half = [&](uint32_t at) { uint16_t h = 0; if (at + 2 <= image.size()) std::memcpy(&h, image.data() + at, 2); return uint32_t(h); };
    for (uint32_t at = kHeaderBytes; at + 4 <= image.size(); at += 4) {
        const uint32_t w = word(at);
        if ((block_of_nothing(w) && !(w & kLoads)) || comparison_with_pc(w)) functions.insert(kRom + at + 4);
        if (w == 0xE25FF004) functions.insert(kRom + at + 4);                               // subs pc, pc, #4: from an exception's mode to the next instruction
        // An address of code that is made from pc, stored, and loaded into pc: the tests do that with ldr and ldm. Addresses of data begin with something else than `always`.
        if ((w & 0xFFFF0F00) == 0xE28F0000 && (w >> 12 & 15) != 15) {
            const uint32_t to = at + 8 + (w & 0xFF);
            if (to & 1) functions.insert(kRom + to);
            else if (!(to & 3) && word(to) >> 28 == 14) functions.insert(kRom + to);
        }
    }
    for (uint32_t at = kHeaderBytes; at + 2 <= image.size(); at += 2) {
        const uint32_t h = half(at);
        if (!thumb_block_of_nothing(h) || half(at + 2) >> 12 == 14) continue;                // the lower half of an ARM word with r12 or with a list of lr and pc
        if (!(h & kThumbLoads)) { functions.insert((kRom + at + 2) | 1); continue; }
        for (uint32_t before = at - 2; before + 16 >= at && before >= kHeaderBytes; before -= 2) {      // where it loads pc from: an adr not far before it
            if (half(before) >> 11 != 0x14) continue;
            functions.insert(((kRom + before + 4) & ~3u) + (half(before) & 0xFF) * 4 + 1);
            break;
        }
    }

    Program p;
    p.name = name;
    p.isa = Isa::V4T;
    p.entry = kRom;
    p.data.push_back({kRom + 4, kHeaderBytes - 4, "the cartridge's header"});
    for (const uint32_t key : functions) {
        Function f;
        f.address = key;
        p.functions.push_back(std::move(f));
    }
    Segment s;
    s.name = "rom";
    s.address = kRom;
    s.size = image.size();
    s.execute = true;
    s.bytes = std::move(image);
    p.segments.push_back(std::move(s));
    return p;
}

}  // namespace roms
