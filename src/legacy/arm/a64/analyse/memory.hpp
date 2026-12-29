// What stands in memory when the guest begins, as far as the file tells: bytes that nobody writes, and the addresses that the loader puts in.
#pragma once
#include "a64/analyse/function.hpp"

#include <optional>
#include <utility>

namespace nue::legacy::arm::tool::a64::find {

// The analysis sees the image at this address, so that a place of the image (what adrp makes) is never mistaken for a small number (what movz makes).
inline constexpr uint64_t kImage = 0x7100000000;

class Memory {
public:
    explicit Memory(const Program& program);
    bool inside(uint64_t address) const;                                                    // in a segment, or right behind it
    // The number that a load reads for as long as the guest runs: in the file, in a segment that is not written, and no relocation or import touches it.
    std::optional<uint64_t> constant(uint64_t address, uint32_t bytes) const;
    std::optional<uint32_t> pointer(uint64_t address) const;                                // the place that a relocation puts there
    const std::vector<std::pair<uint64_t, uint64_t>>& pointers() const { return pointers_; }        // where, what: sorted
    int import(uint64_t offset) const;                                                      // the number of the import whose pointer is there, or -1
private:
    const Program& program_;
    std::vector<std::pair<uint64_t, uint64_t>> pointers_;
    std::vector<std::pair<uint64_t, int>> imports_;
};

}  // namespace nue::legacy::arm::tool::a64::find
