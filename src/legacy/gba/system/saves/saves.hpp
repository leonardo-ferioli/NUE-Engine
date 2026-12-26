// The memory in a cartridge that keeps a game's progress.
#pragma once
#include "nue_legacy/gba/loader/cartridge.hpp"
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {

class SaveMemory {
public:
    // `data`: a .sav file, or empty for a new one. A size that does not fit the kind is cut or filled with 0xFF, and said in the log.
    static std::unique_ptr<SaveMemory> create(SaveKind kind, std::vector<uint8_t> data);
    virtual ~SaveMemory() = default;
    virtual SaveKind kind() const = 0;
    // 0x0E000000 on, bytes: SRAM and flash.
    virtual uint8_t read(uint32_t offset, Cycle now) = 0;
    virtual void write(uint32_t offset, uint8_t value, Cycle now) = 0;
    // 0x0D000000 on: an EEPROM, one bit in each halfword. transfer(): a DMA of `halfwords` begins, whose length tells an EEPROM of 512 bytes from one of 8 KiB.
    virtual void transfer(uint32_t halfwords, bool write) = 0;
    virtual uint16_t read_bit(Cycle now) = 0;
    virtual void write_bit(uint16_t value, Cycle now) = 0;
    virtual std::span<const uint8_t> data() const = 0;
    virtual bool changed() = 0;                                                             // since the last time it was asked
};

}  // namespace nue::legacy::gba
