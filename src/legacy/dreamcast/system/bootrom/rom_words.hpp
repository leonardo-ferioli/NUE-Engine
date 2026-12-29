// The boot ROM's own range as a device: three words that programs were seen to read through pointers that point nowhere, and the font. Everything else reads as 0; the machine writes the first read of each address to the
// log, with who made it.
#pragma once

#include "nue_legacy/dreamcast/system/bootrom.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::dreamcast::system::bootrom {

class RomWords final : public machine::Device {
public:
    static constexpr uint32_t kBytes = 0x200000;
    void set_font(std::span<const uint8_t> font);
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

private:
    uint8_t byte(uint32_t offset) const;
    std::vector<uint8_t> font_;
    bool complained_ = false;
};

}  // namespace nue::legacy::dreamcast::system::bootrom
