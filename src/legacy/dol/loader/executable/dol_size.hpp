// How long a DOL is that lies in something larger: its header does not say it, but where its last section ends.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::dol::loader {

uint64_t dol_file_size(std::span<const uint8_t, 0x100> header);

}  // namespace nue::legacy::dol::loader
