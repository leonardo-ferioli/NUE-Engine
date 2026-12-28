// RAM in one piece, physical addresses, and pages that a chip was told about, through the exports.
#include "test_core.hpp"

using namespace core_test;
using nue::legacy::kPageExecuteRead, nue::legacy::kPageGuard, nue::legacy::kPageNoAccess, nue::legacy::kPageReadOnly, nue::legacy::kPageReadWrite;

namespace {
constexpr uint32_t kAnywhere = 0xFFFFFFFF, kTop = 0x83FE0000;               // below the graphics chip's instance memory and the page database

struct Title : Console {
    uint32_t words = memory(64);
    uint32_t free_pages() { return bridge.memory().free_pages(); }
    uint32_t piece(uint32_t bytes, uint32_t lowest = 0, uint32_t highest = kAnywhere, uint32_t alignment = 0, uint32_t protection = kPageReadWrite) {
        return call("MmAllocateContiguousMemoryEx", {bytes, lowest, highest, alignment, protection});
    }
    void free(uint32_t address) { call("MmFreeContiguousMemory", {address}); }
    uint32_t size(uint32_t address) { return call("MmQueryAllocationSize", {address}); }
    uint32_t physical(uint32_t address) { return call("MmGetPhysicalAddress", {address}); }
    uint32_t user(uint32_t base, uint32_t bytes, uint32_t type = kMemReserve | kMemCommit) {
        word(words) = base;
        word(words + 4) = bytes;
        return call("NtAllocateVirtualMemory", {words, 0, words + 4, type, kPageReadWrite}) == 0 ? word(words) : 0;
    }
    bool release(uint32_t base, uint32_t bytes = 0) {
        word(words) = base;
        word(words + 4) = bytes;
        return call("NtFreeVirtualMemory", {words, words + 4, kMemRelease}) == 0;
    }
};
}  // namespace

TEST_CASE(limits_and_alignment) {
    Title c;
    const uint32_t all = c.free_pages();
    static constexpr struct { uint32_t bytes, lowest, highest, alignment, protection, address; } kRows[] = {
        {1, 0, kAnywhere, 0, kPageReadWrite, kTop - 0x1000},                                                    // the top page
        {0x1001, 0, kAnywhere, 0, kPageReadWrite, kTop - 0x2000},
        {0x5000, 0, kAnywhere, 0x10000, kPageReadWrite, kTop - 0x10000},
        {0x5000, 0, kAnywhere, 0x4000, kPageReadWrite, kTop - 0x8000},
        {0x1000, 0, kAnywhere, 0x800, kPageReadWrite, kTop - 0x1000},                                           // less than a page: of a page
        {0x1000, 0, 0x01000FFF, 0, kPageReadWrite, 0x81000000},                                                 // the page of the last byte belongs to it
        {0x1000, 0, 0x01000000, 0, kPageReadWrite, 0x81000000},
        {0x3000, 0x00100000, 0x00102FFF, 0, kPageReadWrite, 0x80100000},                                        // exactly
        {0x4000, 0x00100000, 0x00102FFF, 0, kPageReadWrite, 0},
        {0x1000, 0x02000000, 0x01000000, 0, kPageReadWrite, 0x81000000},                                        // the higher one of the two is brought down
        {0x1000, 0, 0x00000FFF, 0, kPageReadWrite, 0},                                                          // page 0 is nobody's
        {0, 0, kAnywhere, 0, kPageReadWrite, 0},
        {0x4000000, 0, kAnywhere, 0, kPageReadWrite, 0},                                                        // all of RAM
        {0xFFFFFFFF, 0, kAnywhere, 0, kPageReadWrite, 0},
        {0x1000, 0, kAnywhere, 0, kPageReadWrite | kPageWriteCombine, kTop - 0x1000},
        {0x1000, 0, kAnywhere, 0, kPageReadOnly | kPageNoCache, kTop - 0x1000},
        {0x1000, 0, kAnywhere, 0, 0, 0},                                                                        // what it does not accept: no protection,
        {0x1000, 0, kAnywhere, 0, kPageReadOnly | kPageReadWrite, 0},                                           // two,
        {0x1000, 0, kAnywhere, 0, kPageReadWrite | kPageNoCache | kPageWriteCombine, 0},                        // two ways to cache,
        {0x1000, 0, kAnywhere, 0, kPageExecuteRead, 0},                                                         // code,
        {0x1000, 0, kAnywhere, 0, kPageReadWrite | kPageGuard, 0},                                              // a guard,
        {0x1000, 0, kAnywhere, 0, kPageNoAccess, 0},                                                            // nothing at all
    };
    for (const auto& row : kRows) {
        const uint32_t address = c.piece(row.bytes, row.lowest, row.highest, row.alignment, row.protection), pages = address ? (row.bytes + kPage - 1) / kPage : 0;
        CHECK_EQ(address, row.address);
        CHECK(c.free_pages() == all - pages && c.size(address) == pages * kPage);
        if (!address) continue;
        CHECK(c.call("MmQueryAddressProtect", {address}) == row.protection && c.call("MmIsAddressValid", {address}) == 1);
        c.free(address);
        CHECK(c.free_pages() == all && c.size(address) == 0 && c.call("MmQueryAddressProtect", {address}) == 0 && c.call("MmIsAddressValid", {address}) == 0);
    }
    c.free(0x80200000);                                                         // nothing there: a line in the log, and nothing else
    CHECK(c.free_pages() == all && c.said("80200000"));
}

TEST_CASE(pieces) {
    Title c;
    const uint32_t all = c.free_pages();
    const uint32_t a = c.call("MmAllocateContiguousMemory", {0x3000}), b = c.call("MmAllocateContiguousMemory", {0x2000});
    CHECK(a == kTop - 0x3000 && b == a - 0x2000 && c.size(b) == 0x2000 && c.size(a) == 0x3000 && c.size(a + 0x1234) == 0x2000);
    CHECK(c.size(a - kRamBegin + kWriteCombined) == 0x3000);
    for (uint32_t n = 0; n < 0x3000; n += 4) c.word(a + n) = n;
    c.free(a);
    const uint32_t again = c.call("MmAllocateContiguousMemory", {0x3000});
    CHECK_EQ(again, a);
    bool zero = true;
    for (uint32_t n = 0; n < 0x3000; n += 4) zero &= c.word(a + n) == 0;
    CHECK(zero);
    c.call("MmPersistContiguousMemory", {a, 0x1001, 1});
    const Memory& m = c.bridge.memory();
    CHECK(m.persists(a) && m.persists(a + 0x1000) && !m.persists(a + 0x2000) && !m.persists(b));
    c.call("MmPersistContiguousMemory", {a, 0x1000, 0});
    CHECK(!m.persists(a) && m.persists(a + 0x1000));
    c.free(a - kRamBegin + kWriteCombined);                                     // by its other address
    c.free(b);
    CHECK(c.free_pages() == all && !m.persists(a + 0x1000));
}

// The same byte for the title, for the title through the graphics chip's window, and for a chip.
TEST_CASE(three_views) {
    Title c;
    const uint32_t a = c.piece(0x2000, 0, kAnywhere, 0, kPageReadWrite | kPageWriteCombine), other = a - kRamBegin + kWriteCombined;
    c.word(a + 0x1004) = 0x11223344;
    CHECK(c.word(other + 0x1004) == 0x11223344 && c.bridge.memory().physical().read32(c.physical(a + 0x1004)) == 0x11223344);
    c.word(other + 0x1008) = 0x55667788;
    CHECK(c.word(a + 0x1008) == 0x55667788 && c.bridge.memory().physical().read32(c.physical(other + 0x1008)) == 0x55667788);
    c.bridge.memory().physical().write32(a - kRamBegin, 99);
    CHECK(c.word(a) == 99 && c.word(other) == 99);
    CHECK(c.physical(a + 5) == a + 5 - kRamBegin && c.physical(other) == other && c.physical(0xFD600800) == 0xFD600800);
    CHECK(c.call("MmQueryAddressProtect", {other}) == (kPageReadWrite | kPageWriteCombine) && c.call("MmQueryAddressProtect", {kGfxBase}) == (kPageReadWrite | kPageNoCache));
    CHECK(c.call("MmIsAddressValid", {other}) == 1 && c.call("MmIsAddressValid", {0x90000000}) == 0 && c.physical(0x90000000) == 0);

    // An address for a physical one: the same bytes again. Devices have theirs already
    const uint32_t physical = c.physical(a);
    CHECK(c.word(c.call("MmMapIoSpace", {physical, 0x2000, kPageReadWrite})) == 99 && c.call("MmMapIoSpace", {physical + 4, 0x1000, kPageReadWrite | kPageWriteCombine}) == other + 4);
    CHECK(c.call("MmMapIoSpace", {kGfxBase, 0x1000, kPageReadWrite | kPageNoCache}) == kGfxBase && c.call("MmMapIoSpace", {0xF0001000, 0x1000, kPageReadWrite | kPageWriteCombine}) == 0xF0001000);
    CHECK(c.call("MmMapIoSpace", {physical, 0, kPageReadWrite}) == 0 && c.call("MmMapIoSpace", {physical, 0x1000, kPageReadWrite | kPageGuard}) == 0);
    CHECK(c.call("MmMapIoSpace", {0x10000000, 0x1000, kPageReadWrite}) == 0 && c.said("10000000"));
    c.call("MmUnmapIoSpace", {a, 0x2000});
    CHECK_EQ(c.word(a), 99u);

    // Pages of the user region: a chip finds each of them, and an address for the first leads to all of them only when they lie in a row
    const uint32_t u = c.user(0, 0x3000);
    c.word(u + 0x2FFC) = 7;
    CHECK(c.bridge.memory().physical().read32(c.physical(u + 0x2FFC)) == 7 && c.call("MmMapIoSpace", {c.physical(u), 0x3000, kPageReadWrite}) == u);
    CHECK(c.release(u) && c.physical(u) == 0);
    c.free(a);
}

TEST_CASE(protection_of_a_piece) {
    Title c;
    const uint32_t a = c.piece(0x4000);
    const auto protection = [&](uint32_t address) { return c.call("MmQueryAddressProtect", {address}); };
    c.call("MmSetAddressProtect", {a + 0xFFF, 2, kPageReadWrite | kPageWriteCombine});                          // two pages
    CHECK(protection(a) == (kPageReadWrite | kPageWriteCombine) && protection(a + 0x1000) == protection(a) && protection(a + 0x2000) == kPageReadWrite);
    c.call("MmSetAddressProtect", {a, 0, kPageReadOnly});
    c.call("MmSetAddressProtect", {a, 0x4000, kPageNoAccess});
    CHECK(protection(a) == (kPageReadWrite | kPageWriteCombine) && c.said("MmSetAddressProtect"));
    c.call("MmSetAddressProtect", {a, 0x4000, kPageReadOnly});
    CHECK(protection(a) == kPageReadOnly && protection(a + 0x3FFF) == kPageReadOnly && protection(a - 1) == 0);
    c.free(a);
}

// A page of the title's own keeps its physical address while it is locked, whatever is asked for in the meantime.
TEST_CASE(locked_pages) {
    Title c;
    constexpr uint32_t kMega = 0x100000;
    const uint32_t all = c.free_pages(), u = c.user(0x1000000, 40 * kMega);
    CHECK(u == 0x1000000);
    for (uint32_t n = 0; n < 40; ++n) c.word(u + n * kMega) = n;
    CHECK(c.release(u, 30 * kMega));                                            // 10 MiB stay, in the middle of RAM
    const uint32_t page = u + 35 * kMega, physical = c.physical(page);
    CHECK(physical > 30 * kMega && physical < 40 * kMega);
    c.call("MmLockUnlockBufferPages", {page + 0xFFE, 4, 0});                    // two pages
    c.call("MmLockUnlockPhysicalPage", {physical, 0});
    CHECK(c.bridge.memory().locks(physical) == 2 && c.bridge.memory().locks(c.physical(page + 0x1000)) == 1);
    CHECK(c.piece(45 * kMega) == 0 && c.physical(page) == physical);            // there is that much, but not in one piece
    const uint32_t small_one = c.piece(20 * kMega);
    CHECK(small_one != 0 && c.physical(page) == physical);
    c.free(small_one);
    c.call("MmLockUnlockBufferPages", {page + 0xFFE, 4, 1});
    CHECK(c.piece(45 * kMega) == 0);                                            // locked twice, unlocked once
    c.call("MmLockUnlockPhysicalPage", {physical, 1});
    const uint32_t large = c.piece(45 * kMega);
    CHECK(large != 0 && c.physical(page) != physical && c.size(large) == 45 * kMega);
    bool same = true;
    for (uint32_t n = 30; n < 40; ++n) same &= c.word(u + n * kMega) == n && c.bridge.memory().physical().read32(c.physical(u + n * kMega)) == n;
    CHECK(same);
    // The count goes with the page
    c.call("MmLockUnlockBufferPages", {page, 0x1000, 0});
    const uint32_t now = c.physical(page);
    CHECK_EQ(c.bridge.memory().locks(now), 1u);
    CHECK(c.release(u + 30 * kMega));
    CHECK_EQ(c.bridge.memory().locks(now), 0u);
    c.free(large);
    CHECK_EQ(c.free_pages(), all);
}

TEST_CASE(instance_memory) {
    Title c;
    const uint32_t all = c.free_pages();
    CHECK(c.call("MmClaimGpuInstanceMemory", {0xFFFFFFFF, c.words}) == 0x83FF0000 && c.word(c.words) == 0x10000 && c.free_pages() == all);
    CHECK(c.call("MmClaimGpuInstanceMemory", {0x4FFF, c.words}) == 0x83FF0000 && c.word(c.words) == 0x10000 && c.free_pages() == all + 11);     // 5 pages stay
    CHECK(c.call("MmClaimGpuInstanceMemory", {0x5000, 0}) == 0x83FF0000 && c.free_pages() == all + 11);
    CHECK_EQ(c.piece(0x1000), kTop - 0x1000);                                   // the 11 are not for pieces
}

// An engine reads the kernel's own header.
TEST_CASE(kernel_header) {
    Title c;
    CHECK(c.call("MmIsAddressValid", {0x80010000}) == 1 && (c.word(0x80010000) & 0xFFFF) == 0x5A4D);
    const uint32_t header = 0x80010000 + c.word(0x8001003C);
    CHECK(c.word(header) == 0x00004550 && (c.word(header + 4) & 0xFFFF) == 0x014C && c.word(header + 4) >> 16 == 0 && c.word(header + 24 + 28) == 0x80010000);
    CHECK_EQ(c.piece(0x1000, 0x10000, 0x10FFF), 0u);                            // and nobody is given its page
}

TEST_MAIN_BEGIN
    RUN(limits_and_alignment);
    RUN(pieces);
    RUN(three_views);
    RUN(protection_of_a_piece);
    RUN(locked_pages);
    RUN(instance_memory);
    RUN(kernel_header);
TEST_MAIN_END
