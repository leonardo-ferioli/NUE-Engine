// Partitions made of blocks of 64 bytes. The first one is the head: a word that says what it is, and the partition's number. At the end is a map with a bit for each block behind the head, highest bit first: 0 when it
// is used, one block of map for every 32 KiB or part of it. In between, blocks are put one behind the other: a number, 60 bytes, a check value. Nothing is ever changed in its place; the last block with a number
// is the one that counts, and one whose check value is wrong does not.
#include "nue_legacy/dreamcast/system/flash.hpp"

#include "crc16.hpp"
#include "nue_legacy/machine/endian.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system {

namespace {

constexpr uint32_t kBlock = 64, kNumber = 0, kData = 2, kCheck = 62, kBytesForOneMap = 0x8000;
constexpr char kWord[] = "KATANA_FLASH____";
constexpr uint32_t kWordBytes = sizeof kWord - 1;

constexpr uint32_t map_blocks(const FlashPartition& p) { return (p.bytes + kBytesForOneMap - 1) / kBytesForOneMap; }
constexpr uint32_t map_offset(const FlashPartition& p) { return p.offset + p.bytes - map_blocks(p) * kBlock; }
constexpr uint32_t room(const FlashPartition& p) { return p.bytes / kBlock - 1 - map_blocks(p); }           // blocks that can be written
constexpr uint32_t block_offset(const FlashPartition& p, uint32_t index) { return p.offset + (index + 1) * kBlock; }

bool right(const uint8_t* block) { return machine::load_le<uint16_t>(block + kCheck) == crc16(block, kCheck, 0xFFFF); }

const FlashPartition* of_blocks(unsigned number) {
    const FlashPartition* p = Flash::partition(number);
    return p && p->blocks ? p : nullptr;
}

}  // namespace

bool Flash::has_head(unsigned number) const {
    const FlashPartition* p = of_blocks(number);
    return p && std::memcmp(bytes_.data() + p->offset, kWord, kWordBytes) == 0 && bytes_[p->offset + kWordBytes] == number;
}

void Flash::head(unsigned number) {
    const FlashPartition* p = of_blocks(number);
    if (!p) return;
    std::fill_n(bytes_.begin() + p->offset, p->bytes, uint8_t(0xFF));
    uint8_t* at = bytes_.data() + p->offset;
    std::memcpy(at, kWord, kWordBytes);
    at[kWordBytes] = uint8_t(number);
    at[kWordBytes + 1] = 0;                                        // version
}

uint32_t Flash::used(const FlashPartition& p) const {
    const uint8_t* map = bytes_.data() + map_offset(p);
    uint32_t n = 0;
    while (n < room(p) && !(map[n / 8] & 0x80u >> n % 8)) ++n;
    return n;
}

uint32_t Flash::free_blocks(unsigned number) const {
    const FlashPartition* p = of_blocks(number);
    return p ? room(*p) - used(*p) : 0;
}

bool Flash::last_block(unsigned partition, uint16_t number, uint8_t data[kBlockData]) const {
    const FlashPartition* p = of_blocks(partition);
    if (!p || !has_head(partition)) return false;
    for (uint32_t i = used(*p); i-- > 0;) {
        const uint8_t* block = bytes_.data() + block_offset(*p, i);
        if (machine::load_le<uint16_t>(block + kNumber) != number || !right(block)) continue;
        std::memcpy(data, block + kData, kBlockData);
        return true;
    }
    return false;
}

bool Flash::add_block(unsigned partition, uint16_t number, const uint8_t data[kBlockData]) {
    const FlashPartition* p = of_blocks(partition);
    if (!p || !has_head(partition)) return false;
    uint8_t block[kBlock];
    machine::store_le(block + kNumber, number);
    std::memcpy(block + kData, data, kBlockData);
    machine::store_le(block + kCheck, crc16(block, kCheck, 0xFFFF));
    bool written = false, changed = false;
    // One that somebody wrote to without marking it cannot take the bytes any more: it is marked, and the next one is tried.
    for (uint32_t i = used(*p); i < room(*p) && !written; ++i) {
        const uint8_t bit = uint8_t(~(0x80u >> i % 8));
        clear(block_offset(*p, i), block, kBlock);
        clear(map_offset(*p) + i / 8, &bit, 1);
        written = std::memcmp(bytes_.data() + block_offset(*p, i), block, kBlock) == 0;
        changed = true;
    }
    if (changed) tell();
    return written;
}

bool Flash::compact(unsigned partition) {
    const FlashPartition* p = of_blocks(partition);
    if (!p) return false;
    struct Kept { uint8_t bytes[kBlock]; };
    std::vector<Kept> kept;
    for (uint32_t i = 0, n = has_head(partition) ? used(*p) : 0; i < n; ++i) {
        Kept block;
        std::memcpy(block.bytes, bytes_.data() + block_offset(*p, i), kBlock);
        if (!right(block.bytes)) continue;
        const auto older = std::find_if(kept.begin(), kept.end(), [&](const Kept& k) { return std::memcmp(k.bytes, block.bytes, kData) == 0; });
        if (older != kept.end()) kept.erase(older);
        kept.push_back(block);
    }
    head(partition);
    for (uint32_t i = 0; i < kept.size(); ++i) {
        const uint8_t bit = uint8_t(~(0x80u >> i % 8));
        clear(block_offset(*p, i), kept[i].bytes, kBlock);
        clear(map_offset(*p) + i / 8, &bit, 1);
    }
    tell();
    return true;
}

}  // namespace nue::legacy::dreamcast::system
