// boot.bin, the first 0x440 bytes of a disc (of a Wii's: of its partition with the game).
#include "nue_legacy/dol/loader/disc.hpp"

#include "disc/layout.hpp"
#include "read.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::dol {

bool parse_disc_header(std::span<const uint8_t> boot, DiscHeader& header, std::string* error) {
    using namespace loader;
    header = DiscHeader();
    if (boot.size() < kBootBytes) return give(error, "boot.bin: %zu bytes, and a disc begins with %u", boot.size(), kBootBytes);
    DiscHeader h;
    h.wii = be32(boot, 0x18) == 0x5D1C9EA3;
    if (!h.wii && be32(boot, 0x1C) != 0xC2339F3D) return give(error, "boot.bin: the numbers by which a GameCube and a Wii know their discs are not in it");
    std::memcpy(h.game, boot.data(), 4);
    std::memcpy(h.maker, boot.data() + 4, 2);
    h.disc = boot[6];
    h.version = boot[7];
    h.streaming = boot[8];
    h.stream_buffer = boot[9];
    const uint8_t* const title = boot.data() + 0x20;
    h.title.assign(title, std::find(title, boot.data() + 0x400, uint8_t(0)));

    const unsigned shift = h.wii ? 2 : 0;
    const uint64_t dol = uint64_t(be32(boot, kDolOffset)) << shift, table = uint64_t(be32(boot, kFstOffset)) << shift;
    const uint64_t size = uint64_t(be32(boot, kFstSize)) << shift, largest = uint64_t(be32(boot, kFstLargest)) << shift;
    if (dol < kLoaderOffset || dol > 0xFFFFFFFF) return give(error, "boot.bin: the program cannot be at %llX", static_cast<unsigned long long>(dol));
    if (table < kLoaderOffset || table > 0xFFFFFFFF) return give(error, "boot.bin: the file table cannot be at %llX", static_cast<unsigned long long>(table));
    if (size < 12 || size > kLargestTable) return give(error, "boot.bin: a file table of %llX bytes", static_cast<unsigned long long>(size));
    h.dol_offset = uint32_t(dol);
    h.fst_offset = uint32_t(table);
    h.fst_size = uint32_t(size);
    h.fst_max_size = uint32_t(std::clamp<uint64_t>(largest, size, kLargestTable));      // home-made discs leave it at 0
    header = std::move(h);
    return true;
}

}  // namespace nue::legacy::dol
