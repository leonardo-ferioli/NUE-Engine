#include "nue_legacy/xbox/bridge/memory.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using nue::legacy::kPageReadOnly;

TEST_CASE(user_pages) {
    auto m = Memory::create(kRamRetail);
    CHECK(m != nullptr);
    const uint32_t all = m->free_pages();
    CHECK(m->map(0x10000, 0x3000));
    CHECK_EQ(m->free_pages(), all - 3);
    CHECK(m->mapped(0x10000, 0x3000) && !m->mapped(0x10000, 0x3001) && !m->mapped(0xFFFF));
    CHECK(!m->map(0x12000, 0x1000));                                           // taken
    m->ptr<uint32_t>(0x11FFC)[0] = 0x12345678;
    const uint32_t physical = m->physical_address(0x11FFC);
    CHECK(physical < m->ram_bytes());
    CHECK_EQ(m->physical().read32(physical), 0x12345678u);                     // a chip finds the game's page by its physical address
    m->protect(0x11000, 0x1000, kPageReadOnly);
    CHECK_EQ(m->protection(0x11000), uint32_t(kPageReadOnly));
    m->unmap(0x11000, 0x1000);
    CHECK(m->protection(0x11000) == 0 && m->physical_address(0x11000) == 0xFFFFFFFF && m->free_pages() == all - 2);
    CHECK(m->map(0x11000, 0x1000));
    CHECK_EQ(*m->ptr<uint32_t>(0x11FFC), 0u);
    CHECK(!m->map(0x100000, 0x10000000));                                      // more than there is
    CHECK(!m->map(0x7FFE0000, 0x1000));
}

TEST_CASE(contiguous) {
    auto m = Memory::create(kRamRetail);
    const uint32_t a = m->allocate_contiguous(100), b = m->allocate_contiguous(0x5000, 0, 0xFFFFFFFF, 0x4000);
    CHECK_EQ(a, 0x83FFF000u);                                                  // from the top
    CHECK(b != 0 && b % 0x4000 == 0 && b < a && m->contiguous_size(b) == 0x5000);
    *m->ptr<uint32_t>(b) = 77;
    CHECK_EQ(*m->ptr<uint32_t>(b - kRamBegin + kWriteCombined), 77u);          // the other view
    CHECK_EQ(m->physical().read32(m->physical_address(b)), 77u);
    CHECK_EQ(m->physical_address(b - kRamBegin + kWriteCombined), b - kRamBegin);
    const uint32_t low = m->allocate_contiguous(0x1000, 0x1000, 0xFFFFF);
    CHECK_EQ(low, 0x800FF000u);
    m->free_contiguous(b);
    CHECK_EQ(m->contiguous_size(b), 0u);
    CHECK_EQ(m->allocate_contiguous(kRamRetail), 0u);
    CHECK(m->allocate_contiguous(0x1000) != 0x80000000);
    const uint32_t s = m->allocate_system(20);
    CHECK(s >= kSystemBegin && s < kSystemEnd && m->mapped(s, 20));
}

TEST_CASE(scattered) {
    auto m = Memory::create(1u << 20);
    // Two pages that are neighbours for the game and not in RAM
    CHECK(m->map(0x20000, 0x1000));
    const uint32_t between = m->physical_address(0x20000) / kPage + 1;
    CHECK(m->map(0x90000, 0x1000));
    CHECK(m->map(0x21000, 0x1000));
    CHECK_EQ(m->physical_address(0x90000) / kPage, between);
    const uint32_t first = m->physical_address(0x20000);
    CHECK(m->physical().at(first, 0x1000) == m->ptr(0x20000));
    CHECK(m->physical().at(first, 0x1001) == nullptr);                         // neighbours in RAM, not in the host
    std::memset(m->ptr(0x20FF0), 1, 16);
    std::memset(m->ptr(0x90000), 2, 16);
    uint8_t out[32];
    CHECK(m->physical().read(first + 0xFF0, out, 32));
    CHECK(out[0] == 1 && out[15] == 1 && out[16] == 2 && out[31] == 2);
    CHECK(!m->physical().read((1u << 20) - 16, out, 32));
}

TEST_MAIN_BEGIN
    RUN(user_pages);
    RUN(contiguous);
    RUN(scattered);
TEST_MAIN_END
