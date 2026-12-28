// The rules of NtAllocateVirtualMemory and its family, one by one, through the exports.
#include "test_core.hpp"

#include <exception>
#include <string>

using namespace core_test;
using nue::legacy::kPageExecute, nue::legacy::kPageExecuteRead, nue::legacy::kPageExecuteReadWrite, nue::legacy::kPageExecuteWriteCopy, nue::legacy::kPageGuard, nue::legacy::kPageNoAccess,
    nue::legacy::kPageReadOnly, nue::legacy::kPageReadWrite, nue::legacy::kPageWriteCopy;

namespace {
constexpr uint32_t kInvalid = uint32_t(kStatusInvalidParameter), kBadProtection = uint32_t(kStatusInvalidPageProtection), kConflict = uint32_t(kStatusConflictingAddresses),
                   kFull = uint32_t(kStatusNoMemory), kNothing = uint32_t(kStatusMemoryNotAllocated), kTooLong = uint32_t(kStatusUnableToFreeVm),
                   kNotAtBase = uint32_t(kStatusFreeVmNotAtBase), kNotThere = uint32_t(kStatusNotCommitted);

struct Title : Console {
    uint32_t words = memory(64);                            // base, size, old protection, then what a query gives
    uint32_t all = bridge.memory().free_pages();
    uint32_t free_pages() { return bridge.memory().free_pages(); }
    uint32_t base() { return word(words); }
    uint32_t size() { return word(words + 4); }
    uint32_t old() { return word(words + 8); }
    void set(uint32_t base, uint32_t size) { word(words) = base; word(words + 4) = size; }
    uint32_t allocate(uint32_t base, uint32_t size, uint32_t type, uint32_t protection = kPageReadWrite, uint32_t zero_bits = 0) {
        set(base, size);
        return call("NtAllocateVirtualMemory", {words, zero_bits, words + 4, type, protection});
    }
    uint32_t free(uint32_t base, uint32_t size, uint32_t type) {
        set(base, size);
        return call("NtFreeVirtualMemory", {words, words + 4, type});
    }
    uint32_t protect(uint32_t base, uint32_t size, uint32_t protection) {
        set(base, size);
        return call("NtProtectVirtualMemory", {words, words + 4, protection, words + 8});
    }
    MemoryInformation query(uint32_t address) {
        CHECK_EQ(call("NtQueryVirtualMemory", {address, words + 16}), 0u);
        return *k.ptr<MemoryInformation>(words + 16);
    }
    // Does a query of `address` say this? The base is always the page that was asked for.
    bool is(uint32_t address, uint32_t range, uint32_t bytes, uint32_t state, uint32_t protection, uint32_t at_first = kPageReadWrite) {
        const MemoryInformation i = query(address);
        const bool good = i.BaseAddress == (address & ~0xFFFu) && i.AllocationBase == range && i.RegionSize == bytes && i.State == state && i.Protect == protection &&
                          i.AllocationProtect == (range ? at_first : 0) && i.Type == (range ? kMemPrivate : 0);
        if (!good) std::printf("  %08X: base %08X range %08X (%X) size %X state %X protection %X type %X\n", address, i.BaseAddress, i.AllocationBase, i.AllocationProtect, i.RegionSize, i.State, i.Protect, i.Type);
        return good;
    }
};
constexpr uint32_t kBoth = kMemReserve | kMemCommit;
}  // namespace

// What it refuses, and with which status. Nothing changes then, not even the two words of the title.
TEST_CASE(allocate_refuses) {
    static constexpr struct { const char* what; uint32_t base, zero_bits, size, type, protection, status; } kRows[] = {
        {"size 0", 0, 0, 0, kMemReserve, kPageReadWrite, kInvalid},
        {"a base in the kernel's half", 0x80000000, 0, 0x1000, kMemReserve, kPageReadWrite, kInvalid},
        {"a base in the last 128 KiB of the user's", 0x7FFE0000, 0, 0x1000, kMemReserve, kPageReadWrite, kInvalid},
        {"an end behind that", 0x7FFD0000, 0, 0x10001, kMemReserve, kPageReadWrite, kInvalid},
        {"22 zero bits", 0, 22, 0x1000, kMemReserve, kPageReadWrite, kInvalid},
        {"one zero bit, which is no limit", 0, 1, 0x1000, kMemReserve, kPageReadWrite, kInvalid},
        {"nothing to do", 0, 0, 0x1000, 0, kPageReadWrite, kInvalid},
        {"nothing but a direction", 0, 0, 0x1000, kMemTopDown, kPageReadWrite, kInvalid},
        {"an unknown flag", 0, 0, 0x1000, kMemReserve | 0x400000, kPageReadWrite, kInvalid},
        {"a flag of the other function", 0, 0, 0x1000, kMemReserve | kMemRelease, kPageReadWrite, kInvalid},
        {"a reset with something else", 0x500000, 0, 0x1000, kMemReset | kMemCommit, kPageReadWrite, kInvalid},
        {"no protection", 0, 0, 0x1000, kMemReserve, 0, kBadProtection},
        {"copy on write", 0, 0, 0x1000, kMemReserve, kPageWriteCopy, kBadProtection},
        {"copy on write of code", 0, 0, 0x1000, kMemReserve, kPageExecuteWriteCopy, kBadProtection},
        {"two protections", 0, 0, 0x1000, kMemReserve, kPageReadOnly | kPageReadWrite, kBadProtection},
        {"one of data and one of code", 0, 0, 0x1000, kMemReserve, kPageReadOnly | kPageExecuteRead, kBadProtection},
        {"a guard on nothing", 0, 0, 0x1000, kMemReserve, kPageNoAccess | kPageGuard, kBadProtection},
        {"two ways to cache", 0, 0, 0x1000, kMemReserve, kPageReadWrite | kPageNoCache | kPageWriteCombine, kBadProtection},
        {"an unknown bit of protection", 0, 0, 0x1000, kMemReserve, kPageReadWrite | 0x800, kBadProtection},
        {"a commit where nothing is reserved", 0x500000, 0, 0x1000, kMemCommit, kPageReadWrite, kConflict},
        {"a commit from a range into none", 0x40F000, 0, 0x1001, kMemCommit, kPageReadWrite, kConflict},
        {"a reset where nothing is reserved", 0x500000, 0, 0x1000, kMemReset, kPageReadWrite, kConflict},
        {"a range that is taken", 0x40F000, 0, 0x1000, kMemReserve, kPageReadWrite, kConflict},
        {"a range that is taken at its end", 0x3F0000, 0, 0x10001, kMemReserve, kPageReadWrite, kConflict},
        {"the first 64 KiB", 0x1000, 0, 0x1000, kMemReserve, kPageReadWrite, kConflict},
        {"more addresses than there are", 0, 0, 0x7FFE0000, kMemReserve, kPageReadWrite, kFull},
        {"more RAM than there is", 0, 0, 0x5000000, kMemReserve | kMemCommit, kPageReadWrite, kFull},
        {"more RAM than there is, at an address", 0x1000000, 0, 0x5000000, kMemReserve | kMemCommit, kPageReadWrite, kFull},
        {"no address with so many zero bits", 0, 15, 0x10001, kMemReserve, kPageReadWrite, kFull},
    };
    Title c;
    CHECK_EQ(c.allocate(0x400000, 0x10000, kMemReserve), 0u);
    for (const auto& row : kRows) {
        const uint32_t status = c.allocate(row.base, row.size, row.type, row.protection, row.zero_bits);
        if (status != row.status) std::printf("  %s: %08X\n", row.what, status);
        CHECK_EQ(status, row.status);
        CHECK(c.base() == row.base && c.size() == row.size && c.free_pages() == c.all);
    }
    CHECK(c.is(0x410000, 0, 0x7FFE0000 - 0x410000, kMemFree, kPageNoAccess));       // what those that found no RAM had reserved is free again
    CHECK(c.is(0x400000, 0x400000, 0x10000, kMemReserve, 0));
}

TEST_CASE(reserve_and_commit) {
    Title c;
    CHECK(c.allocate(0x412345, 0x1001, kMemReserve) == 0 && c.base() == 0x410000 && c.size() == 0x2000);      // down to 64 KiB, up to 4 KiB
    CHECK(c.free_pages() == c.all && c.call("MmIsAddressValid", {0x410000}) == 0);
    CHECK(c.allocate(0x410FFF, 2, kMemCommit) == 0 && c.base() == 0x410000 && c.size() == 0x2000);            // every page the bytes touch
    CHECK(c.free_pages() == c.all - 2 && c.word(0x410FFC) == 0 && c.word(0x411FFC) == 0);
    c.word(0x410010) = 0x1234;
    CHECK(c.allocate(0x410000, 0x1000, kMemCommit, kPageReadOnly) == 0 && c.free_pages() == c.all - 2);       // again: the bytes stay, the protection is the new one
    CHECK(c.word(0x410010) == 0x1234 && c.is(0x410000, 0x410000, 0x1000, kMemCommit, kPageReadOnly) && c.is(0x411000, 0x410000, 0x1000, kMemCommit, kPageReadWrite));
    CHECK(c.allocate(0x410800, 0x1000, kMemReset) == 0 && c.base() == 0x410000 && c.size() == 0x2000 && c.word(0x410010) == 0x1234);
    CHECK(c.allocate(0x800000, 0x3000, kBoth | kMemNoZero | kMemTopDown, kPageExecuteReadWrite) == 0 && c.base() == 0x800000 && c.free_pages() == c.all - 5);
    CHECK(c.is(0x800000, 0x800000, 0x3000, kMemCommit, kPageReadWrite, kPageExecuteReadWrite));               // the processor knows no pages without code
    CHECK(c.allocate(0, 0x2FFF, kMemCommit) == 0 && c.base() != 0 && c.size() == 0x3000 && c.free_pages() == c.all - 8);      // without an address a commit reserves too
    CHECK(c.free(c.base(), 0, kMemRelease) == 0 && c.free(0x800000, 0, kMemRelease) == 0 && c.free(0x410000, 0, kMemRelease) == 0);
    CHECK_EQ(c.free_pages(), c.all);

    static constexpr struct { uint32_t given, read; } kProtections[] = {
        {kPageNoAccess, kPageNoAccess}, {kPageReadOnly, kPageReadOnly}, {kPageReadWrite, kPageReadWrite}, {kPageExecute, kPageReadOnly}, {kPageExecuteRead, kPageReadOnly},
        {kPageExecuteReadWrite, kPageReadWrite}, {kPageReadWrite | kPageGuard, kPageReadWrite | kPageGuard}, {kPageReadOnly | kPageNoCache, kPageReadOnly | kPageNoCache},
        {kPageReadWrite | kPageWriteCombine, kPageReadWrite | kPageWriteCombine}, {kPageExecuteRead | kPageGuard | kPageNoCache, kPageReadOnly | kPageGuard | kPageNoCache},
    };
    for (const auto& p : kProtections) {
        CHECK_EQ(c.allocate(0x600000, 0x1000, kBoth, p.given), 0u);
        CHECK(c.is(0x600000, 0x600000, 0x1000, kMemCommit, p.read, p.given) && c.call("MmQueryAddressProtect", {0x600FFF}) == p.read);
        CHECK_EQ(c.call("MmIsAddressValid", {0x600000}), uint32_t(!(p.read & (kPageNoAccess | kPageGuard))));
        CHECK_EQ(c.free(0x600000, 0, kMemRelease), 0u);
    }
    CHECK_EQ(c.free_pages(), c.all);
}

// Where a range goes without an address.
TEST_CASE(search) {
    Title c;
    const auto next = [&](uint32_t bytes, uint32_t more = 0, uint32_t zero_bits = 0) { return c.allocate(0, bytes, kMemReserve | more, kPageReadWrite, zero_bits) == 0 ? c.base() : 0; };
    CHECK(next(0x1000) == 0x10000 && next(0x1000) == 0x20000 && next(0x20000) == 0x30000 && next(0x1000) == 0x50000);
    CHECK_EQ(c.free(0x20000, 0, kMemRelease), 0u);
    CHECK(next(0x1000) == 0x20000 && next(0x1000) == 0x60000);                  // the place that was freed last, then on from there
    CHECK_EQ(c.free(0x30000, 0, kMemRelease), 0u);
    CHECK(next(0x30000) == 0x70000);                                            // too large for that place
    CHECK_EQ(c.allocate(0x7FFC0000, 0x20000, kMemReserve), 0u);                 // up to the last address: nothing is behind it
    CHECK(next(0x1000) == 0xA0000);                                             // so from there down: the nearest hole, from its beginning
    CHECK_EQ(c.free(0x7FFC0000, 0, kMemRelease), 0u);
    CHECK(next(0x1000, kMemTopDown) == 0x7FFD0000 && next(0x10000, kMemTopDown) == 0x7FFC0000 && next(0x11000, kMemTopDown) == 0x7FFA0000);
    CHECK_EQ(c.free(0x7FFC0000, 0, kMemRelease), 0u);
    CHECK(next(0x10000, 0, 13) == 0x30000);                                     // below 0x80000: what is freed last is no better
    CHECK(next(0x10000, 0, 13) == 0x40000 && next(0x10000, 0, 13) == 0);
    CHECK(next(0x10000, kMemTopDown, 8) == 0xFF0000);
    CHECK_EQ(c.free_pages(), c.all);
}

TEST_CASE(free_refuses) {
    static constexpr struct { const char* what; uint32_t base, size, type, status; } kRows[] = {
        {"nothing to do", 0x400000, 0, 0, kInvalid},
        {"both at once", 0x400000, 0, kMemDecommit | kMemRelease, kInvalid},
        {"a flag of the other function", 0x400000, 0, kMemRelease | kMemCommit, kInvalid},
        {"a base that is too high", 0x7FFF0000, 0, kMemRelease, kInvalid},
        {"an end that is too high", 0x7FFE0000, 0x10000, kMemRelease, kInvalid},
        {"nothing there", 0x500000, 0, kMemRelease, kNothing},
        {"nothing there, behind a range", 0x408000, 0x1000, kMemDecommit, kNothing},
        {"past the end", 0x407000, 0x1001, kMemRelease, kTooLong},
        {"past the end, without its pages", 0x407000, 0x2000, kMemDecommit, kTooLong},
        {"all of it, but not its base", 0x401000, 0, kMemRelease, kNotAtBase},
        {"all its pages, but not its base", 0x401000, 0, kMemDecommit, kNotAtBase},
    };
    Title c;
    CHECK(c.allocate(0x400000, 0x8000, kMemReserve) == 0 && c.allocate(0x400000, 0x4000, kMemCommit) == 0);
    for (const auto& row : kRows) {
        const uint32_t status = c.free(row.base, row.size, row.type);
        if (status != row.status) std::printf("  %s: %08X\n", row.what, status);
        CHECK_EQ(status, row.status);
        CHECK(c.base() == row.base && c.size() == row.size && c.free_pages() == c.all - 4);
    }
    CHECK(c.free(0x400000, 0, kMemRelease) == 0 && c.free_pages() == c.all);
}
TEST_CASE(decommit_and_release) {
    Title c;
    CHECK_EQ(c.allocate(0x400000, 0x10000, kBoth), 0u);
    c.word(0x403004) = 7;
    CHECK(c.free(0x402FFF, 2, kMemDecommit) == 0 && c.base() == 0x402000 && c.size() == 0x2000 && c.free_pages() == c.all - 14);
    CHECK(c.is(0x400000, 0x400000, 0x2000, kMemCommit, kPageReadWrite) && c.is(0x402000, 0x400000, 0x2000, kMemReserve, 0) && c.is(0x404000, 0x400000, 0xC000, kMemCommit, kPageReadWrite));
    CHECK(c.free(0x402000, 0x2000, kMemDecommit) == 0 && c.free_pages() == c.all - 14);             // twice does no harm
    CHECK(c.allocate(0x402000, 0x2000, kMemCommit) == 0 && c.word(0x403004) == 0);                  // new pages are zero
    CHECK(c.is(0x400000, 0x400000, 0x10000, kMemCommit, kPageReadWrite));                           // and one with their neighbours
    CHECK(c.free(0x400000, 0, kMemDecommit) == 0 && c.size() == 0x10000 && c.free_pages() == c.all && c.is(0x400000, 0x400000, 0x10000, kMemReserve, 0));

    // Unlike Windows: a part from the middle
    CHECK_EQ(c.allocate(0x400000, 0x10000, kMemCommit), 0u);
    c.word(0x404000) = 1;
    c.word(0x40B000) = 2;
    CHECK(c.free(0x405000, 0x3000, kMemRelease) == 0 && c.base() == 0x405000 && c.size() == 0x3000 && c.free_pages() == c.all - 13);
    CHECK(c.is(0x400000, 0x400000, 0x5000, kMemCommit, kPageReadWrite) && c.is(0x405000, 0, 0x3000, kMemFree, kPageNoAccess) && c.is(0x408000, 0x408000, 0x8000, kMemCommit, kPageReadWrite));
    CHECK(c.word(0x404000) == 1 && c.word(0x40B000) == 2);
    CHECK_EQ(c.allocate(0x404000, 0x2000, kMemCommit), kConflict);                                  // from one range over the hole
    CHECK(c.free(0x400000, 0x1000, kMemRelease) == 0 && c.is(0x401000, 0x401000, 0x4000, kMemCommit, kPageReadWrite));
    CHECK(c.free(0x40F000, 0x1000, kMemRelease) == 0 && c.is(0x408000, 0x408000, 0x7000, kMemCommit, kPageReadWrite));
    CHECK(c.free(0x401000, 0, kMemRelease) == 0 && c.free(0x408000, 0, kMemRelease) == 0 && c.free_pages() == c.all);
    CHECK(c.is(0x10000, 0, 0x7FFD0000, kMemFree, kPageNoAccess));                                   // the holes are one again

    // The title may keep the two words in the memory that it frees
    CHECK_EQ(c.allocate(0x400000, 0x1000, kBoth), 0u);
    c.word(0x400000) = 0x400000;
    c.word(0x400004) = 0;
    CHECK(c.call("NtFreeVirtualMemory", {0x400000, 0x400004, kMemRelease}) == 0 && c.free_pages() == c.all);
}

TEST_CASE(protect) {
    Title c;
    CHECK(c.allocate(0x400000, 0x8000, kMemReserve) == 0 && c.allocate(0x400000, 0x4000, kMemCommit) == 0);
    static constexpr struct { uint32_t base, size, protection, status; } kRows[] = {
        {0x400000, 0, kPageReadOnly, kInvalid}, {0x7FFE0000, 0x1000, kPageReadOnly, kInvalid}, {0x7FFD0000, 0x10001, kPageReadOnly, kInvalid},
        {0x400000, 0x1000, 0, kBadProtection}, {0x400000, 0x1000, kPageWriteCopy, kBadProtection}, {0x500000, 0x1000, kPageReadOnly, kConflict},
        {0x407000, 0x1001, kPageReadOnly, kConflict}, {0x404000, 0x1000, kPageReadOnly, kNotThere}, {0x403000, 0x1001, kPageReadOnly, kNotThere},
    };
    for (const auto& row : kRows) {
        CHECK_EQ(c.protect(row.base, row.size, row.protection), row.status);
        CHECK(c.base() == row.base && c.size() == row.size && c.is(0x400000, 0x400000, 0x4000, kMemCommit, kPageReadWrite));
    }
    CHECK(c.protect(0x401234, 0x1000, kPageExecuteRead) == 0 && c.base() == 0x401000 && c.size() == 0x2000 && c.old() == kPageReadWrite);
    CHECK(c.is(0x400000, 0x400000, 0x1000, kMemCommit, kPageReadWrite) && c.is(0x401000, 0x400000, 0x2000, kMemCommit, kPageReadOnly) && c.is(0x402000, 0x400000, 0x1000, kMemCommit, kPageReadOnly) &&
          c.is(0x403000, 0x400000, 0x1000, kMemCommit, kPageReadWrite) && c.is(0x404000, 0x400000, 0x4000, kMemReserve, 0));
    CHECK(c.protect(0x401000, 0x3000, kPageReadWrite | kPageGuard) == 0 && c.old() == kPageReadOnly);           // of the first page
    CHECK(c.protect(0x400000, 0x4000, kPageReadWrite) == 0 && c.is(0x400000, 0x400000, 0x4000, kMemCommit, kPageReadWrite));
    CHECK(c.free(0x400000, 0, kMemRelease) == 0 && c.free_pages() == c.all);
}

TEST_CASE(query) {
    Title c;
    CHECK(c.is(0, 0, 0x10000, kMemFree, kPageNoAccess) && c.is(0xF123, 0, 0x1000, kMemFree, kPageNoAccess));    // the first 64 KiB, which are never given out
    CHECK(c.allocate(0x30000, 0x3000, kMemReserve, kPageNoAccess) == 0 && c.allocate(0x40000, 0x1000, kMemReserve, kPageReadOnly) == 0);
    CHECK(c.is(0x1FFFF, 0, 0x11000, kMemFree, kPageNoAccess) && c.is(0x31000, 0x30000, 0x2000, kMemReserve, 0, kPageNoAccess) && c.is(0x33000, 0, 0xD000, kMemFree, kPageNoAccess));
    CHECK(c.is(0x40000, 0x40000, 0x1000, kMemReserve, 0, kPageReadOnly) && c.is(0x41000, 0, 0x7FFE0000 - 0x41000, kMemFree, kPageNoAccess));
    CHECK(c.call("NtQueryVirtualMemory", {0x7FFE0000, c.words + 16}) == kInvalid && c.call("NtQueryVirtualMemory", {0x80000000, c.words + 16}) == kInvalid);
    CHECK(c.is(0x7FFDFFFF, 0, 0x1000, kMemFree, kPageNoAccess));
}

// A pointer that leads nowhere is an access violation, not the end of the host program. Nobody handles it here, so the run ends with a text.
TEST_CASE(bad_pointer) {
    for (const uint32_t pointer : {0u, 0x500000u, 0xC0000000u}) {
        Title c;
        std::string text;
        try { c.call("NtAllocateVirtualMemory", {c.words, 0, pointer, kMemReserve, kPageReadWrite}); } catch (const std::exception& e) { text = e.what(); }
        if (text.find("C0000005") == std::string::npos) std::printf("  %08X: %s\n", pointer, text.c_str());
        CHECK(text.find("C0000005") != std::string::npos);
        CHECK_EQ(c.free_pages(), c.all);
    }
}

TEST_MAIN_BEGIN
    RUN(allocate_refuses);
    RUN(reserve_and_commit);
    RUN(search);
    RUN(free_refuses);
    RUN(decommit_and_release);
    RUN(protect);
    RUN(query);
    RUN(bad_pointer);
TEST_MAIN_END
