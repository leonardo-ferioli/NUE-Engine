#include "nue_legacy/dol/audio/audio.hpp"

#include <bit>

namespace nue::legacy::dol {

uint32_t program_hash(std::span<const uint8_t> code) {
    uint32_t hash = 0;
    for (const uint8_t byte : code) hash = std::rotl(hash ^ byte, 3);
    return hash;
}

}  // namespace nue::legacy::dol
