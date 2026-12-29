// The registers of the console and the devices behind them. A table answers which device an address belongs to: by pages of 4 KiB, and by 64 bytes in the pages that
// several devices share. Smaller neighbours are told apart by a look at the list.
#pragma once
#include "machine/note.hpp"
#include "nue_legacy/dol/bridge/bus.hpp"

#include <array>
#include <vector>

namespace nue::legacy::dol::bridge {

class BusImpl final : public Bus {
public:
    void attach(uint32_t physical, uint32_t bytes, Device& device) override;
    uint32_t read(uint32_t physical, uint32_t bytes) override;
    void write(uint32_t physical, uint32_t value, uint32_t bytes) override;
private:
    static constexpr uint32_t kFirst = 0x08000000, kBytes = 0x06000000;                 // the EFB window, then 0x0C000000 and 0x0D000000
    static constexpr uint32_t kPage = 4096, kCell = 64, kCells = kPage / kCell;
    static constexpr uint16_t kNobody = 0, kShared = 0x7FFF, kDivided = 0x8000;         // otherwise: the place in ranges_, plus one
    struct Range { uint32_t first, bytes; Device* device; };

    const Range* find(uint32_t physical) const;
    const Range* search(uint32_t physical) const;
    std::array<uint16_t, kCells>& divide(uint32_t page);
    void nobody(const char* what, uint32_t physical, uint32_t bytes);

    std::vector<Range> ranges_;
    std::array<uint16_t, kBytes / kPage> pages_{};                                      // kDivided | place in cells_, or as above
    std::vector<std::array<uint16_t, kCells>> cells_;
    Seen seen_;
};

}  // namespace nue::legacy::dol::bridge
