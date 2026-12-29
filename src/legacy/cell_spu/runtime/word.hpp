// An instruction word of the local store.
#pragma once
#include <cstdint>
#include <cstring>

namespace nue::legacy::cell_spu {

inline uint32_t word_at(const uint8_t* ls, uint32_t pc) {
    uint32_t w;
    std::memcpy(&w, ls + pc, sizeof w);
    return __builtin_bswap32(w);
}

}  // namespace nue::legacy::cell_spu
