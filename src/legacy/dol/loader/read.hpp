// What the readers of these files share: big-endian numbers at an offset, ranges that cannot overflow, and errors with numbers in them.
#pragma once
#include "nue_legacy/ppc/big_endian.hpp"

#include <cstdint>
#include <span>
#include <string>

namespace nue::legacy::dol::loader {

inline uint32_t be16(std::span<const uint8_t> bytes, size_t at) { return ppc::from_be<uint16_t>(bytes.data() + at); }
inline uint32_t be32(std::span<const uint8_t> bytes, size_t at) { return ppc::from_be<uint32_t>(bytes.data() + at); }
inline bool within(uint64_t offset, uint64_t size, uint64_t all) { return offset <= all && size <= all - offset; }
inline uint64_t align_up(uint64_t value, uint64_t to) { return (value + to - 1) / to * to; }

// Puts the text into `error` when there is one, and returns false.
[[gnu::format(printf, 2, 3)]] bool give(std::string* error, const char* format, ...);

}  // namespace nue::legacy::dol::loader
