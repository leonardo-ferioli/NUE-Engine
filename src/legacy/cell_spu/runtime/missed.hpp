// What run() interpreted, counted for the whole process.
#pragma once
#include "runtime/extent.hpp"

#include <atomic>
#include <cstdint>

namespace nue::legacy::cell_spu {

struct MissedCode {
    uint64_t hash = 0;                                                  // code_hash() of its extent, with what lay between the instructions when it was met first
    std::atomic<uint64_t> instructions{0};
};
// The entry of this code, which stays where it is. `identity`: of UnknownCode. `first`: nobody asked for it before.
MissedCode& missed_code(const uint8_t* ls, const Extent& extent, uint64_t identity, bool& first);

}  // namespace nue::legacy::cell_spu
