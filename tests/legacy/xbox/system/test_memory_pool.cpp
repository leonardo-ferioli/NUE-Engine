// The kernel's own region through the exports: pool, whole pages, stacks, the counts, and the functions of development kits.
#include "test_core.hpp"

using namespace core_test;
using nue::legacy::kPageExecuteReadWrite, nue::legacy::kPageGuard, nue::legacy::kPageNoAccess, nue::legacy::kPageReadOnly, nue::legacy::kPageReadWrite;

TEST_CASE(pool) {
    Console c;
    const uint32_t all = c.bridge.memory().free_pages();
    static constexpr struct { uint32_t bytes, size, pages; } kRows[] = {
        {0, 8, 0}, {1, 8, 0}, {8, 8, 0}, {9, 16, 0}, {100, 104, 0}, {4080, 4080, 1}, {4081, 4096, 1}, {4096, 4096, 1}, {4097, 8192, 2}, {100000, 102400, 25},
    };
    for (const auto& row : kRows) {
        const uint32_t block = c.call("ExAllocatePoolWithTag", {row.bytes, 0x21544547});
        CHECK(block >= kSystemBegin && block < kSystemEnd && block % 16 == 0);
        CHECK_EQ(c.call("ExQueryPoolBlockSize", {block}), row.size);
        const uint32_t taken = all - c.bridge.memory().free_pages();
        CHECK((row.bytes < 4080 ? taken <= 1 : taken == row.pages) && (row.bytes <= 4080 || block % kPage == 0));      // a small one shares a page, or begins one
        if (block % kPage) CHECK_EQ(c.word(block - 4), 0x21544547u);                                       // the tag, where a debugger looks
        CHECK(c.call("MmIsAddressValid", {block}) == 1 && c.call("MmQueryAddressProtect", {block}) == kPageReadWrite);
        std::memset(c.k.ptr<uint8_t>(block), 0xA5, row.size);
        c.call("ExFreePool", {block});
        CHECK_EQ(c.bridge.memory().free_pages(), all);
    }
    const uint32_t a = c.call("ExAllocatePool", {40}), b = c.call("ExAllocatePool", {40});
    CHECK(a != b && c.word(a) == 0 && c.word(a - 4) == 0x656E6F4E);
    c.call("ExFreePool", {a});
    CHECK(c.call("ExAllocatePool", {40}) == a);
    c.call("ExFreePool", {a});
    c.call("ExFreePool", {b});
    c.call("ExFreePool", {0});
    CHECK(!c.said("ExFreePool"));
    c.call("ExFreePool", {b + 16});
    CHECK(c.said("ExFreePool") && c.bridge.memory().free_pages() == all);
}

TEST_CASE(system_memory) {
    Console c;
    const uint32_t all = c.bridge.memory().free_pages();
    static constexpr struct { uint32_t bytes, protection, given_back, pages; } kRows[] = {
        {100, kPageReadWrite, 100, 1}, {4096, kPageReadOnly, 4096, 1}, {4097, kPageReadWrite, 0, 2}, {0x3000, kPageReadWrite | kPageWriteCombine, 0x3000, 3}, {0x90000, kPageReadWrite, 0, 144},
        {0, kPageReadWrite, 0, 0}, {0x1000, kPageReadOnly | kPageReadWrite, 0, 0}, {0x1000, kPageExecuteReadWrite, 0, 0}, {0x1000, kPageReadWrite | kPageNoCache | kPageWriteCombine, 0, 0},
        {0x1000, 0, 0, 0}, {kRamRetail, kPageReadWrite, 0, 0},
    };
    for (const auto& row : kRows) {
        const uint32_t address = c.call("MmAllocateSystemMemory", {row.bytes, row.protection});
        CHECK((address != 0) == (row.pages != 0) && address % kPage == 0 && all - c.bridge.memory().free_pages() == row.pages);
        if (!address) continue;
        CHECK(c.call("MmQueryAllocationSize", {address}) == row.pages * kPage && c.call("MmQueryAddressProtect", {address}) == row.protection && c.word(address + row.pages * kPage - 4) == 0);
        CHECK_EQ(c.call("MmFreeSystemMemory", {address, row.given_back}), row.pages);
        CHECK(c.bridge.memory().free_pages() == all && c.call("MmIsAddressValid", {address}) == 0);
    }
    CHECK(c.call("MmFreeSystemMemory", {0xD8000000, 0x1000}) == 0 && c.said("MmFreeSystemMemory"));

    const uint32_t top = c.call("MmCreateKernelStack", {0x2800, 0});                                       // the first use of a stack is below its top
    CHECK(top % kPage == 0 && all - c.bridge.memory().free_pages() == 3);
    CHECK(c.call("MmIsAddressValid", {top - 4}) == 1 && c.call("MmIsAddressValid", {top - 0x3000}) == 1 && c.call("MmIsAddressValid", {top - 0x3001}) == 0);
    const uint32_t next = c.call("MmCreateKernelStack", {0x1000, 1});
    CHECK(next == top + 0x2000 && c.bridge.memory().pages(PageUse::Debugger) == 1);
    c.call("MmDeleteKernelStack", {top, top - 0x3000});
    c.call("MmDeleteKernelStack", {next, next - 0x1000});
    CHECK_EQ(c.bridge.memory().free_pages(), all);
    c.call("MmDeleteKernelStack", {next, next - 0x1000});
    CHECK(c.said("MmDeleteKernelStack"));
    CHECK_EQ(c.call("MmCreateKernelStack", {0, 0}), 0u);
}

TEST_CASE(statistics) {
    Console c;
    const uint32_t s = c.memory(40), words = c.memory(8);
    const auto ask = [&] { c.word(s) = 36; CHECK_EQ(c.call("MmQueryStatistics", {s}), 0u); };
    for (const uint32_t length : {0u, 32u, 35u, 37u}) {
        c.word(s) = length;
        c.word(s + 4) = 0x77;
        CHECK(c.call("MmQueryStatistics", {s}) == uint32_t(kStatusInvalidParameter) && c.word(s + 4) == 0x77);
    }
    CHECK_EQ(c.call("MmQueryStatistics", {0}), uint32_t(kStatusInvalidParameter));
    c.word(s + 36) = 0x77;
    ask();
    CHECK(c.word(s + 4) == 0x4000 && c.word(s + 8) == c.bridge.memory().free_pages() && c.word(s + 12) == 0 && c.word(s + 16) == 0 && c.word(s + 32) == 0 && c.word(s + 36) == 0x77);
    uint32_t before[9];
    std::memcpy(before, c.k.ptr<uint8_t>(s), 36);
    CHECK(before[6] != 0 && before[7] != 0);                                                                // the kernel's own pool, the stack that stands for "no thread"

    c.word(words) = 0;
    c.word(words + 4) = 0x100000;
    CHECK_EQ(c.call("NtAllocateVirtualMemory", {words, 0, words + 4, kMemReserve, kPageReadWrite}), 0u);
    c.word(words + 4) = 0x5000;
    CHECK_EQ(c.call("NtAllocateVirtualMemory", {words, 0, words + 4, kMemCommit, kPageReadWrite}), 0u);
    const uint32_t pool = c.call("ExAllocatePool", {0x3000}), stack = c.call("MmCreateKernelStack", {0x2000, 0}), piece = c.call("MmAllocateContiguousMemory", {0x7000});
    ask();
    CHECK(c.word(s + 8) == before[2] - 5 - 3 - 2 - 7 && c.word(s + 12) == 0x5000 && c.word(s + 16) == 0x100000);
    CHECK(c.word(s + 20) == before[5] && c.word(s + 24) == before[6] + 3 && c.word(s + 28) == before[7] + 2 && c.word(s + 32) == 0);
    CHECK_EQ(c.word(c.word(c.variable("MmGlobalData") + 8)), c.word(s + 8));                                // the kernel's variable has the same number, all the time
    c.call("ExFreePool", {pool});
    c.call("MmDeleteKernelStack", {stack, stack - 0x2000});
    c.call("MmFreeContiguousMemory", {piece});
    c.word(words + 4) = 0;
    CHECK_EQ(c.call("NtFreeVirtualMemory", {words, words + 4, kMemRelease}), 0u);
    ask();
    CHECK_EQ(std::memcmp(before, c.k.ptr<uint8_t>(s), 36), 0);
}

TEST_CASE(development_kit) {
    Console c;
    const uint32_t all = c.bridge.memory().free_pages(), saved = c.memory(4);
    CHECK_EQ(c.call("MmDbgQueryAvailablePages"), all);
    const uint32_t a = c.call("MmDbgAllocateMemory", {0x2001, kPageReadOnly});
    CHECK(a != 0 && c.call("MmDbgQueryAvailablePages") == all - 3 && c.word(a + 0x2FFC) == 0 && c.bridge.memory().pages(PageUse::Debugger) == 3);
    CHECK(c.call("MmDbgWriteCheck", {a + 0x1010, saved}) == a + 0x1010 && c.word(saved) != 0);
    CHECK(c.call("MmQueryAddressProtect", {a + 0x1000}) == kPageReadWrite && c.call("MmQueryAddressProtect", {a}) == kPageReadOnly);
    c.call("MmDbgReleaseAddress", {a + 0x1010, saved});
    CHECK_EQ(c.call("MmQueryAddressProtect", {a + 0x1000}), uint32_t(kPageReadOnly));
    CHECK(c.call("MmDbgWriteCheck", {saved, saved}) == saved && c.word(saved) == 0);                        // writable already: nothing to undo
    c.word(saved) = 5;
    CHECK(c.call("MmDbgWriteCheck", {0x90000000, saved}) == 0 && c.word(saved) == 0);
    c.call("MmDbgReleaseAddress", {a, saved});
    CHECK_EQ(c.call("MmQueryAddressProtect", {a}), uint32_t(kPageReadOnly));
    CHECK(c.call("MmDbgAllocateMemory", {0x1000, kPageGuard | kPageReadWrite}) == 0 && c.call("MmDbgAllocateMemory", {0x1000, kPageNoAccess}) == 0);
    CHECK(c.call("MmDbgFreeMemory", {a, 0}) == 3 && c.call("MmDbgQueryAvailablePages") == all && c.call("MmDbgFreeMemory", {a, 0}) == 0);
}

TEST_MAIN_BEGIN
    RUN(pool);
    RUN(system_memory);
    RUN(statistics);
    RUN(development_kit);
TEST_MAIN_END
