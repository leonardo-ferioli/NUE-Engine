// The numbers by which bytes are recognised again. One changed word always gives another number; several do but for one chance in 2 to the 64.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::xbox::gfx::tex {

uint64_t hash_bytes(const uint8_t* bytes, size_t count);

// A page is compared in sixteen parts. Each part is four lines of 64 bytes, 1024 apart, so that every part has something of the whole page.
constexpr uint32_t kPageParts = 16;
// Of one part, and of it only what lies from `first` up to `end`, both counted from where the page begins.
uint64_t hash_part(const uint8_t* page, uint32_t part, uint32_t first, uint32_t end);

}  // namespace nue::legacy::xbox::gfx::tex
