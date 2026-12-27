// Mapper registers after Pan Docs (MBC1.md, MBC2.md, MBC3.md, MBC5.md, CC0).
#include "analyse/rom_view.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {
namespace {

// An MBC1 with several games has its upper register wired one bit lower. Each game has a header of its own, with the same 48 bytes at 0104 as the first one: that is how such a cartridge is told from a large game.
bool several_games(const std::vector<uint8_t>& rom) {
    if (rom.size() != 0x100000) return false;
    const auto first = rom.begin() + 0x104, end = first + 48;
    if (std::all_of(first, end, [&](uint8_t b) { return b == *first; })) return false;
    return std::equal(first, end, first + 0x10 * 0x4000);
}

Mapper mapper_of(const std::vector<uint8_t>& rom) {
    switch (rom.size() > 0x147 ? rom[0x147] : 0) {
        case 0x01: case 0x02: case 0x03: return several_games(rom) ? Mapper::mbc1_multi : Mapper::mbc1;
        case 0x05: case 0x06: return Mapper::mbc2;
        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: return Mapper::mbc3;
        case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: return Mapper::mbc5;
        case 0x22: case 0xFC: case 0xFE: case 0xFF: return Mapper::plain;
        case 0x0B: case 0x0C: case 0x0D: case 0x20: case 0xFD: return Mapper::other;
        default: return rom.size() > 0x8000 ? Mapper::mbc5 : Mapper::none;           // more than two banks and no mapper cannot be: taken for the one with the fewest rules
    }
}

}  // namespace

RomView::RomView(const std::vector<uint8_t>& rom) : rom_(rom), banks_(unsigned(rom.size() / 0x4000)), mapper_(mapper_of(rom)) {}

isa::Instruction RomView::decode(const Location& where, int other) const {
    uint8_t bytes[3] = {};
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned address = where.address + i;
        if (address >> 14 == where.window) bytes[i] = rom_[size_t(where.bank) * 0x4000 + (address & 0x3FFF)];
        else if (where.window == 0 && other >= 0 && unsigned(other) < banks_) bytes[i] = rom_[size_t(other) * 0x4000 + (address & 0x3FFF)];
    }
    return isa::decode(where.address, bytes);
}

Register RomView::selected_by(uint16_t address) const {
    const unsigned part = address >> 13;                           // of 8 KiB
    if (banks_ <= 2 || part > 3) return Register::none;
    switch (mapper_) {
        case Mapper::mbc1: case Mapper::mbc1_multi:
            if (part == 1) return Register::low;
            if (part == 0 || !low_window_changes()) return Register::none;
            return part == 2 ? Register::high : Register::mode;
        case Mapper::mbc2: return part < 2 && (address & 0x100) ? Register::low : Register::none;
        case Mapper::mbc3: case Mapper::plain: return part == 1 ? Register::low : Register::none;
        case Mapper::mbc5:
            if (part != 1) return Register::none;
            if (address < 0x3000) return Register::low;
            return banks_ > 256 ? Register::high : Register::none;
        case Mapper::none: case Mapper::other: break;
    }
    return Register::none;
}

int RomView::shown(unsigned window, const Registers& r) const {
    const unsigned upper = mapper_ == Mapper::mbc1_multi ? 4 : 5;
    if (window == 0) {
        if (!low_window_changes() || (r.mode >= 0 && !(r.mode & 1))) return 0;
        return r.mode < 0 || r.high < 0 ? -1 : int((unsigned(r.high & 3) << upper) % banks_);
    }
    if (banks_ <= 2) return int(banks_) - 1;
    if (r.low < 0) return -1;
    unsigned low = unsigned(r.low);
    switch (mapper_) {
        case Mapper::mbc1: case Mapper::mbc1_multi:                // zero is looked for in all five bits, also where only four of them count
            low &= 0x1F;
            if (!low) low = 1;
            if (!low_window_changes()) return int(low % banks_);
            if (r.high < 0) return -1;
            return int((unsigned(r.high & 3) << upper | (low & ((1u << upper) - 1))) % banks_);
        case Mapper::mbc2:
            low &= 0x0F;
            return int((low ? low : 1) % banks_);
        case Mapper::mbc3:
            low &= banks_ > 128 ? 0xFF : 0x7F;
            return int((low ? low : 1) % banks_);
        case Mapper::mbc5:
            if (banks_ <= 256) return int(low % banks_);
            return r.high < 0 ? -1 : int((unsigned(r.high & 1) << 8 | low) % banks_);
        case Mapper::plain: return int(low % banks_);
        case Mapper::none: case Mapper::other: break;
    }
    return -1;
}

Registers RomView::showing(uint16_t bank) const {
    if (mapper_ == Mapper::mbc1_multi) return {bank & 0x0F, bank >> 4, -1};
    if (mapper_ == Mapper::mbc1) return {bank & 0x1F, bank >> 5, -1};
    return {bank & 0xFF, bank >> 8, -1};
}

}  // namespace nue::legacy::sm83::recomp
