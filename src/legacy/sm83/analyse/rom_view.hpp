// The ROM as the analysis looks at it: bytes by location, and which bank a write of the program shows. Of the mappers only what chooses a bank of ROM is here, so the tool needs no console's loader.
#pragma once

#include "config/config.hpp"
#include "isa/isa.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::sm83::recomp {

// `plain`: one register at 2000-3FFF whose value is the bank (HuC1, HuC3, MBC7, the camera). `other`: chooses banks in a way that is not followed (MMM01, MBC6, TAMA5).
enum class Mapper : uint8_t { none, mbc1, mbc1_multi, mbc2, mbc3, mbc5, plain, other };

// The registers that choose a bank: the low bits, the bits above them, and the mode of the MBC1, in which the upper ones also change what is at 0000.
enum class Register : uint8_t { low, high, mode, none };
struct Registers { int low = -1, high = -1, mode = -1; };          // -1: nobody knows

class RomView {
public:
    // Keeps a reference. The size is a power of two of at least 32 KiB (Config::rom).
    explicit RomView(const std::vector<uint8_t>& rom);
    Mapper mapper() const { return mapper_; }
    unsigned banks() const { return banks_; }
    bool inside(const Location& where) const { return where.bank < banks_; }
    uint8_t byte(const Location& where) const { return rom_[where.offset()]; }
    // The bytes behind 3FFF are those of the bank `other`, or zero if that is -1.
    isa::Instruction decode(const Location& where, int other = -1) const;

    // Which register a write to this address goes to. `none` also when the ROM is too small for it to make a difference.
    Register selected_by(uint16_t address) const;
    // The bank in a window, or -1 when it depends on a register that is not known.
    int shown(unsigned window, const Registers& r) const;
    // What the registers hold while `bank` is at 4000, in as far as that says it.
    Registers showing(uint16_t bank) const;
    static Registers power_on() { return {1, 0, 0}; }              // bank 1 is at 4000 on every one of them
    // Another bank than 0 can be at 0000: an MBC1 of more than 512 KiB, and one with several games.
    bool low_window_changes() const { return mapper_ == Mapper::mbc1_multi || (mapper_ == Mapper::mbc1 && banks_ > 32); }

private:
    const std::vector<uint8_t>& rom_;
    unsigned banks_;
    Mapper mapper_;
};

}  // namespace nue::legacy::sm83::recomp
