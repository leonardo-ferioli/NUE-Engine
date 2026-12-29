// Sorted lists: a table with the first block of each list, blocks that name their length and the next one. The lists are built here, and what the accelerator gets is compared with the blocks laid end to end in the
// order that the table and the links say.
#include "holly_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

constexpr uint32_t kTable = 0x6810, kBase = 0x6814, kWide = 0x6818, kTimes32 = 0x681C, kStart = 0x6820, kRead = 0x6860;
constexpr uint32_t kBlocks = 0x0C100000, kTableAt = 0x0C000100;
constexpr uint32_t kListOver = 1, kAllOver = 2;

struct Setup : Rig {
    explicit Setup(const system::HollySettings& settings = one_cycle_a_byte()) : Rig(settings), accelerator(bus) { bus.devices.add(0x10000000, 0x04000000, accelerator, "tile accelerator"); }
    Recorder accelerator;

    // A block of `units` times 32 bytes at kBlocks + offset, and its bytes at the end of `out`.
    void block(uint32_t offset, uint32_t units, uint32_t next, std::vector<uint8_t>* out = nullptr) {
        fill(kBlocks + offset, units * 32);
        put(kBlocks + offset + 0x18, {units == 256 ? 0 : units, next});
        if (!out) return;
        const std::vector<uint8_t> bytes = memory(kBlocks + offset, units * 32);
        out->insert(out->end(), bytes.begin(), bytes.end());
    }
};

}  // namespace

// Three lists in a table of 16 bits, links in units of 32 bytes; the second one is empty.
TEST_CASE(a_table_of_halves) {
    Setup c;
    std::vector<uint8_t> expected;
    c.block(0x1000, 2, 0x40, &expected);
    c.block(0x0800, 1, kListOver, &expected);
    c.block(0x2000, 3, kAllOver, &expected);
    const uint16_t table[] = {0x1000 / 32, kListOver, 0x2000 / 32};
    for (uint32_t i = 0; i < 3; ++i) c.bus.write(kTableAt + 2 * i, table[i], 2);
    c.set(kTable, kTableAt);
    c.set(kBase, kBlocks);
    c.set(kTimes32, 1);
    c.set(kStart, 1);
    CHECK_EQ(c.get(kStart), 1u);
    c.bus.advance(expected.size() - 1);
    CHECK_EQ(c.count(kSortDmaDone), 0u);
    c.bus.advance(32);                                             // reading the table takes a few cycles as well
    CHECK_EQ(c.count(kSortDmaDone), 1u);
    CHECK_EQ(c.get(0x6900), 1u << 20);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK_EQ(c.get(kRead), 3u);
    CHECK_EQ(c.get(kTable), kTableAt + 32);                        // behind the 32 bytes that it read
    CHECK(c.accelerator.at_one_address(0x10000000));
    CHECK(c.accelerator.all() == expected);
}

// The same with whole addresses in 32 bits: nine lists, more than 32 bytes of table.
TEST_CASE(a_table_of_words) {
    Setup c(one_cycle_a_byte(0x40));                               // and more than one piece
    std::vector<uint8_t> expected;
    std::vector<uint32_t> table;
    for (uint32_t i = 0; i < 9; ++i) {
        const uint32_t at = 0x40000 - i * 0x4000;
        c.block(at, 1 + i, at + 0x2000, &expected);
        c.block(at + 0x2000, 1, i == 8 ? kAllOver : kListOver, &expected);
        table.push_back(at);
    }
    c.put(kTableAt, table);
    c.set(kTable, kTableAt);
    c.set(kBase, kBlocks);
    c.set(kWide, 1);
    c.set(kStart, 1);
    CHECK(c.until(kSortDmaDone, 100000) >= expected.size());
    CHECK_EQ(c.count(kSortDmaDone), 1u);
    CHECK_EQ(c.get(kRead), 9u);
    CHECK_EQ(c.get(kTable), kTableAt + 64);
    CHECK(c.accelerator.all() == expected);
    CHECK(c.accelerator.blocks.back().when > c.accelerator.blocks.front().when);                                  // it took its time in between
}

TEST_CASE(the_longest_block) {
    Setup c;
    std::vector<uint8_t> expected;
    c.block(0, 256, kAllOver, &expected);                          // its length is written as 0
    c.put(kTableAt, {0});
    c.set(kTable, kTableAt);
    c.set(kBase, kBlocks);
    c.set(kWide, 1);
    c.set(kStart, 1);
    CHECK(c.until(kSortDmaDone, 100000) >= 8192);
    CHECK_EQ(c.count(kSortDmaDone), 1u);
    CHECK(c.accelerator.all() == expected);
}

// Blocks in a ring: on the console it never ends, and the program goes on meanwhile. So here.
TEST_CASE(a_ring) {
    Setup c;
    c.block(0x100, 1, 0x200);
    c.block(0x200, 1, 0x100);
    c.put(kTableAt, {0x100});
    c.set(kTable, kTableAt);
    c.set(kBase, kBlocks);
    c.set(kWide, 1);
    c.set(kStart, 1);
    c.bus.advance(1000000);
    CHECK_EQ(c.count(kSortDmaDone), 0u);
    CHECK_EQ(c.get(kStart), 1u);
    CHECK(c.accelerator.all().size() >= 1000000 && c.accelerator.all().size() < 1100000);
    c.set(kStart, 0);
    c.accelerator.blocks.clear();
    c.bus.advance(1000000);
    CHECK(c.accelerator.blocks.empty());
    CHECK_EQ(c.count(kSortDmaDone), 0u);
}

TEST_CASE(out_of_memory) {
    Setup c;
    c.put(kTableAt, {0x100});
    c.set(kTable, kTableAt);
    c.set(kBase, 0x08000000);                                      // where the console has nothing
    c.set(kWide, 1);
    c.set(kStart, 1);
    c.bus.advance(100000);
    CHECK_EQ(c.count(kSortDmaDone), 0u);
    CHECK_EQ(c.get(0x6908), 1u << 28);
    CHECK_EQ(c.get(kStart), 0u);
    CHECK(c.accelerator.blocks.empty());
}

TEST_MAIN_BEGIN
RUN(a_table_of_halves);
RUN(a_table_of_words);
RUN(the_longest_block);
RUN(a_ring);
RUN(out_of_memory);
TEST_MAIN_END
