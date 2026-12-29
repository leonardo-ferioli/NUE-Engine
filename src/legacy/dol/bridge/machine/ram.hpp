// The console's memory chips, as devices reach them: by physical address, or with a pointer of the program.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <cstdint>

namespace nue::legacy::dol::bridge {

class Ram final : public Memory {
public:
    Ram(uint8_t* base, uint32_t first, uint32_t second) : base_(base), first_(first), second_(second) {}
    uint8_t* at(uint32_t physical, uint32_t bytes) override;
    // The same memory behind an address of the program at or above 0xC0000000: the views without a cache, and the locked cache, which no device reaches.
    uint8_t* view(uint32_t address, uint32_t bytes);
private:
    uint8_t* base_;                 // of the arena
    uint32_t first_, second_;
};

}  // namespace nue::legacy::dol::bridge
