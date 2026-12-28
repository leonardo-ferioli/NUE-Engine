#include "nue_legacy/xbox/bridge/memory.hpp"
#include "nue_test.h"

#include <vector>

using namespace nue::legacy::xbox;
using nue::legacy::kPageReadOnly;
using nue::legacy::kPageReadWrite;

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
    CHECK_EQ(a, 0x83FDF000u);                                                  // from the top, below what the kernel and the graphics chip have there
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

// The kernel's data: whole pages and blocks, each with a page of RAM behind it.
TEST_CASE(kernel_pages) {
    auto m = Memory::create(kRamRetail);
    const uint32_t all = m->free_pages();
    const uint32_t a = m->allocate_pages(0x3001, PageUse::System, kPageReadOnly), b = m->allocate_pages(0x1000, PageUse::Pool);
    CHECK(a == kSystemBegin && b == a + 0x4000 && m->free_pages() == all - 5);
    CHECK(m->pages(PageUse::System) == 4 && m->pages(PageUse::Pool) == 1 && m->use(a) == PageUse::System && m->protection(a + 0x3000) == kPageReadOnly);
    CHECK(m->system_size(a) == 0x4000 && m->system_size(a + 0x1000) == 0x3000 && m->mapped(a, 0x5000) && !m->mapped(a, 0x5001));
    *m->ptr<uint32_t>(a + 0x2004) = 99;
    CHECK_EQ(m->physical().read32(m->physical_address(a + 0x2004)), 99u);      // a chip may be given a page of the pool
    CHECK_EQ(m->guest_address(m->physical_address(a + 0x2004)), a + 0x2004);
    CHECK_EQ(m->release_pages(a + 0x1000, 0x1000), 1u);                        // one from the middle: what is before it ends there
    CHECK(m->system_size(a) == 0x1000 && m->system_size(a + 0x1000) == 0 && m->system_size(a + 0x2000) == 0x2000 && !m->mapped(a + 0x1000));
    CHECK_EQ(m->allocate_pages(0x1000, PageUse::System), a + 0x1000);          // the hole
    CHECK_EQ(*m->ptr<uint32_t>(a + 0x1004), 0u);
    CHECK(m->release_pages(a) == 1 && m->release_pages(a) == 0 && m->release_pages(a + 0x1000) == 1 && m->release_pages(a + 0x2000, 0x10000) == 2 && m->release_pages(b) == 1);
    CHECK_EQ(m->free_pages(), all);
    CHECK_EQ(m->allocate_pages(0x5000, PageUse::System), a);                   // the holes are one again
    for (uint32_t n = 0; n < 0x5000; n += 4) if (*m->ptr<uint32_t>(a + n)) { CHECK(!"zeroed"); break; }
    CHECK_EQ(m->release_pages(a), 5u);

    const uint32_t stack = m->allocate_pages(0x4000, PageUse::Stack, kPageReadWrite, kPage, true);
    CHECK(stack == a + 0x1000 && !m->mapped(stack - 4) && m->mapped(stack, 0x4000) && m->pages(PageUse::Stack) == 4);
    CHECK_EQ(m->allocate_pages(0x1000, PageUse::System), stack + 0x4000);      // not where the guard is
    CHECK(m->release_pages(stack) == 4 && m->release_pages(stack + 0x4000) == 1 && m->free_pages() == all);
    CHECK_EQ(m->allocate_pages(0x100000, PageUse::System, kPageReadWrite, 0x10000), a);
    CHECK_EQ(m->allocate_system(1, 0x10000), a + 0x100000);
    CHECK(m->free_system(a) && m->free_system(a + 0x100000) && !m->free_system(a) && m->free_pages() == all);
    CHECK_EQ(m->allocate_pages(kRamRetail, PageUse::System), 0u);
}
TEST_CASE(blocks) {
    auto m = Memory::create(kRamRetail);
    const uint32_t all = m->free_pages();
    const uint32_t a = m->allocate_system(20), b = m->allocate_system(1), whole = m->allocate_system(4080), more = m->allocate_system(4081);
    CHECK(a % 16 == 0 && b % 16 == 0 && a / kPage == b / kPage && whole % kPage == 16 && more % kPage == 0 && m->free_pages() == all - 3);
    CHECK(m->system_size(a) == 24 && m->system_size(b) == 8 && m->system_size(whole) == 4080 && m->system_size(more) == 4096 && m->system_size(a + 16) == 0);
    CHECK(!m->free_system(a + 16) && !m->free_system(a + 4) && !m->free_system(a / kPage * kPage) && m->release_pages(a) == 0);
    CHECK_EQ(m->allocate_system(100, 256) % 256, 0u);
    CHECK_EQ(m->allocate_system(4000, 256) % kPage, 0u);
    CHECK_EQ(m->allocate_system(16, 24), 0u);

    // Many, in no order: nothing overlaps, everything is zero when it is given, and at the end no page is missing
    auto fresh = Memory::create(kRamRetail);
    struct Block { uint32_t address, bytes; uint8_t mark; };
    std::vector<Block> blocks;
    uint32_t seed = 1;
    const auto random = [&](uint32_t below) { seed = seed * 1103515245 + 12345; return (seed >> 8) % below; };
    bool zero = true, kept = true;
    for (uint32_t n = 0; n < 20000; ++n) {
        if (blocks.empty() || random(100) < 52) {
            const uint32_t bytes = random(10) ? random(300) + 1 : random(9000) + 1;
            const Block x{fresh->allocate_system(bytes), bytes, uint8_t(n)};
            for (uint32_t i = 0; i < bytes; ++i) zero &= fresh->ptr(x.address)[i] == 0;
            std::memset(fresh->ptr(x.address), x.mark, bytes);
            blocks.push_back(x);
        } else {
            const uint32_t which = random(uint32_t(blocks.size()));
            const Block x = blocks[which];
            for (uint32_t i = 0; i < x.bytes; ++i) kept &= fresh->ptr(x.address)[i] == x.mark;
            kept &= fresh->free_system(x.address);
            blocks[which] = blocks.back();
            blocks.pop_back();
        }
    }
    CHECK(zero && kept && !blocks.empty());
    for (const Block& x : blocks) kept &= fresh->free_system(x.address);
    CHECK(kept && fresh->pages(PageUse::Pool) == 0 && fresh->free_pages() == all);
}

// What lies in the way of a large piece moves in RAM and stays where the game sees it, unless a chip has its address.
TEST_CASE(moved) {
    auto m = Memory::create(1u << 20);
    const uint32_t all = m->free_pages();
    CHECK(m->map(0x10000, 100 * kPage));
    for (uint32_t n = 0; n < 100; ++n) *m->ptr<uint32_t>(0x10000 + n * kPage) = 1000 + n;
    m->unmap(0x10000, 50 * kPage);
    const uint32_t last = 0x10000 + 99 * kPage, before = m->physical_address(last);
    m->lock(before, true);
    m->lock(before, true);
    CHECK_EQ(m->allocate_contiguous(144 * kPage), 0u);
    CHECK_EQ(m->physical_address(last), before);
    m->lock(before, false);
    CHECK(m->allocate_contiguous(144 * kPage) == 0 && m->locks(before) == 1);
    m->lock(before, false);
    const uint32_t piece = m->allocate_contiguous(144 * kPage);
    CHECK(piece != 0 && m->contiguous_size(piece) == 144 * kPage && m->free_pages() == all - 50 - 144);
    CHECK(m->physical_address(last) != before && m->guest_address(before) == kRamBegin + before);
    bool same = true;
    for (uint32_t n = 50; n < 100; ++n) {
        const uint32_t address = 0x10000 + n * kPage;
        same &= *m->ptr<uint32_t>(address) == 1000 + n && m->physical().read32(m->physical_address(address)) == 1000 + n && m->guest_address(m->physical_address(address)) == address;
    }
    CHECK(same);
    for (uint32_t n = 0; n < 144; ++n) same &= *m->ptr<uint32_t>(piece + n * kPage) == 0;
    CHECK(same);
    CHECK_EQ(m->free_contiguous(piece + 100 * kPage), 44u);                    // its end; the rest stays an allocation
    CHECK(m->contiguous_size(piece) == 100 * kPage && m->free_contiguous(piece) == 100 && m->free_contiguous(piece) == 0);
    m->unmap(0x10000, 100 * kPage);
    CHECK_EQ(m->free_pages(), all);
}

// All of RAM as pages of the game, then in pieces: 128 MiB are 32768 pages.
TEST_CASE(all_of_it) {
    auto m = Memory::create(kRamDebug);
    const uint32_t all = m->free_pages();
    CHECK_EQ(all, 32768u - 2 - 32 - 16);                                       // page 0, the kernel, 4 bytes for each page, instance memory
    CHECK(!m->map(0x100000, (all + 1) * kPage));
    CHECK(m->map(0x100000, all * kPage) && m->free_pages() == 0 && m->mapped(0x100000, all * kPage));
    CHECK(!m->map(0x40000000, kPage) && m->allocate_contiguous(1) == 0 && m->allocate_system(1) == 0);
    for (uint32_t n = 0; n < all; n += 2) m->unmap(0x100000 + n * kPage, kPage);
    CHECK_EQ(m->free_pages(), (all + 1) / 2);
    const uint32_t piece = m->allocate_contiguous(m->free_pages() / 2 * kPage);      // no two pages in a row are free: every other one moves
    CHECK(piece != 0 && m->free_contiguous(piece) == (all + 1) / 2 / 2);
    for (uint32_t n = 0; n < 50000; ++n) {
        const uint32_t address = 0x40000000 + n % 7 * kPage;
        if (!m->map(address, kPage)) { CHECK(!"a page"); break; }
        m->unmap(address, kPage);
    }
    m->unmap(0x100000, all * kPage);
    CHECK_EQ(m->free_pages(), all);
    // Whatever was there before, a page is zero when it is given
    bool zero = true;
    CHECK(m->map(0x100000, 3000 * kPage));
    std::memset(m->ptr(0x100000), 0xCC, 3000 * kPage);
    for (uint32_t n = 0; n < 3000; n += 3) m->unmap(0x100000 + n * kPage, kPage);
    m->unmap(0x100000 + 1000 * kPage, 200 * kPage);
    CHECK(m->map(0x100000 + 999 * kPage, kPage) && m->map(0x100000 + 1000 * kPage, 200 * kPage));
    for (uint32_t at = 999 * kPage; at < 1200 * kPage; at += 4) zero &= *m->ptr<uint32_t>(0x100000 + at) == 0;
    CHECK(zero && *m->ptr<uint32_t>(0x100000 + 1201 * kPage) == 0xCCCCCCCC);
    m->unmap(0, 0x7FFE0000);
    CHECK_EQ(m->free_pages(), all);
}

TEST_CASE(top_of_ram) {
    auto m = Memory::create(kRamRetail);
    const uint32_t all = m->free_pages();
    CHECK(m->claim_instance_memory(0xFFFFFFFF) == 0x83FF0000 && m->free_pages() == all);
    CHECK(m->claim_instance_memory(0x5000) == 0x83FF0000 && m->free_pages() == all + 11);
    CHECK(m->claim_instance_memory(0x5000) == 0x83FF0000 && m->claim_instance_memory(0x10000) == 0x83FF0000 && m->free_pages() == all + 11);
    CHECK_EQ(m->allocate_contiguous(kPage), 0x83FDF000u);                      // those pages are for the game's own, not for a piece
    CHECK(m->use(kKernelImage) == PageUse::Kernel && m->mapped(kKernelImage) && m->use(0x80000000) == PageUse::Kernel);
    const uint32_t shown = m->allocate_system(4);
    m->show_free_pages(shown);
    CHECK_EQ(*m->ptr<uint32_t>(shown), m->free_pages());
    CHECK(m->map(0x10000, 0x7000) && *m->ptr<uint32_t>(shown) == m->free_pages());
    m->unmap(0x10000, 0x7000);
    CHECK_EQ(*m->ptr<uint32_t>(shown), m->free_pages());
}

// Pieces that the next executable finds again.
TEST_CASE(next_executable) {
    auto first = Memory::create(1u << 20), second = Memory::create(1u << 20);
    const uint32_t all = second->free_pages(), a = first->allocate_contiguous(0x3000), b = first->allocate_contiguous(0x2000);
    CHECK_EQ(b, a - 0x2000);
    for (uint32_t n = 0; n < 0x5000; n += 4) *first->ptr<uint32_t>(b + n) = b + n;
    CHECK(first->persistent().empty());
    first->persist(b, 0x4000, true);                                           // all of b, and of a all but its last page
    first->protect(b, 1, kPageReadOnly);
    const std::vector<Memory::Piece> pieces = first->persistent();
    CHECK(pieces.size() == 3 && !pieces[0].ends && pieces[1].ends && pieces[2].ends && pieces[2].bytes.size() == 0x2000);       // b is two: its pages are protected differently

    CHECK(second->map(0x10000, (all - 4) * kPage));                             // only four are left, and somebody has the first of those pages: it moves, three times
    const uint32_t last = 0x10000 + (all - 5) * kPage;
    *second->ptr<uint32_t>(last) = 5;
    CHECK_EQ(kRamBegin + second->physical_address(last), b);
    CHECK(second->restore(pieces) && second->free_pages() == 0 && second->physical_address(last) + kRamBegin == a + 0x2000);
    CHECK(second->contiguous_size(b) == 0x2000 && second->contiguous_size(a) == 0x2000 && second->protection(b) == kPageReadOnly && second->protection(a) == kPageReadWrite);
    bool same = true;
    for (uint32_t n = 0; n < 0x4000; n += 4) same &= *second->ptr<uint32_t>(b + n) == b + n;
    CHECK(same && second->persists(b) && second->persists(a + 0x1000) && *second->ptr<uint32_t>(last) == 5);
    CHECK(!second->restore(pieces));                                           // they are there already
    CHECK(second->free_contiguous(a) == 2 && second->free_contiguous(b) == 2 && second->persistent().empty());
    second->unmap(0, 0x7FFE0000);
    CHECK_EQ(second->free_pages(), all);
}

TEST_MAIN_BEGIN
    RUN(user_pages);
    RUN(contiguous);
    RUN(scattered);
    RUN(kernel_pages);
    RUN(blocks);
    RUN(moved);
    RUN(all_of_it);
    RUN(top_of_ram);
    RUN(next_executable);
TEST_MAIN_END
