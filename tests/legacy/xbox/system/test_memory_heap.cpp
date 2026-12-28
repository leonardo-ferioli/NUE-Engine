// What titles do with the memory functions: a heap that grows and shrinks, RAM that runs out and comes back, an executable that is there before anything else.
#include "test_core.hpp"
#include "legacy/xbox/xbe_builder.hpp"

#include <vector>

using namespace core_test;
using nue::legacy::kPageReadWrite;

namespace {
constexpr uint32_t kFull = uint32_t(kStatusNoMemory);

struct Title : Console {
    uint32_t words = memory(64);
    uint32_t free_pages() { return bridge.memory().free_pages(); }
    uint32_t allocate(uint32_t& base, uint32_t size, uint32_t type) {
        word(words) = base;
        word(words + 4) = size;
        const uint32_t status = call("NtAllocateVirtualMemory", {words, 0, words + 4, type, kPageReadWrite});
        base = word(words);
        return status;
    }
    uint32_t free(uint32_t base, uint32_t size, uint32_t type) {
        word(words) = base;
        word(words + 4) = size;
        return call("NtFreeVirtualMemory", {words, words + 4, type});
    }
    bool holds(uint32_t base, uint32_t bytes, uint32_t seed) {
        for (uint32_t n = 0; n < bytes; n += 4) if (word(base + n) != (base + n) * seed) return false;
        return true;
    }
    void fill(uint32_t base, uint32_t bytes, uint32_t seed) { for (uint32_t n = 0; n < bytes; n += 4) word(base + n) = (base + n) * seed; }
};
}  // namespace

// The run-time library's heap: 1 MiB reserved, the first 64 KiB committed, more in steps as blocks are asked for; what it has not used for long goes back; a second segment.
TEST_CASE(life_of_a_heap) {
    Title c;
    const uint32_t all = c.free_pages();
    for (int again = 0; again < 3; ++again) {
        uint32_t heap = 0;
        CHECK_EQ(c.allocate(heap, 0x100000, kMemReserve), 0u);
        CHECK(heap == 0x10000 && c.free_pages() == all);
        uint32_t committed = 0;
        for (const uint32_t step : {0x10000u, 0x1000u, 0x4000u, 0x10000u, 0x23000u, 0xB8000u}) {
            uint32_t at = heap + committed;
            CHECK_EQ(c.allocate(at, step, kMemCommit), 0u);
            CHECK(at == heap + committed && c.word(at) == 0 && c.word(at + step - 4) == 0);
            c.fill(at, step, 0x9E3779B1);
            committed += step;
            CHECK_EQ(c.free_pages(), all - committed / kPage);
        }
        CHECK(committed == 0x100000 && c.holds(heap, committed, 0x9E3779B1));
        uint32_t behind = heap + committed;                                     // no step further
        CHECK_EQ(c.allocate(behind, 0x1000, kMemCommit), uint32_t(kStatusConflictingAddresses));

        uint32_t second = 0;
        CHECK(c.allocate(second, 0x200000, kMemReserve | kMemCommit) == 0 && second == heap + 0x100000);
        CHECK_EQ(c.free(heap + 0x40000, 0x80000, kMemDecommit), 0u);
        CHECK(c.free_pages() == all - 0x300 + 0x80 && c.holds(heap, 0x40000, 0x9E3779B1) && c.holds(heap + 0xC0000, 0x40000, 0x9E3779B1));
        uint32_t back = heap + 0x50000;
        CHECK(c.allocate(back, 0x2000, kMemCommit) == 0 && c.word(back) == 0 && c.word(back + 0x1FFC) == 0);
        CHECK(c.free(second, 0, kMemRelease) == 0 && c.free(heap, 0, kMemRelease) == 0);
        CHECK_EQ(c.free_pages(), all);
    }
}

TEST_CASE(out_of_ram) {
    Title c;
    const uint32_t all = c.free_pages();
    uint32_t given = 0;
    for (int again = 0; again < 2; ++again) {
        std::vector<uint32_t> blocks;
        uint32_t status = 0;
        while (true) {
            uint32_t block = 0;
            status = c.allocate(block, 0x100000, kMemReserve | kMemCommit);
            if (status) { CHECK_EQ(block, 0u); break; }
            c.word(block) = block;
            c.word(block + 0xFFFFC) = block;
            blocks.push_back(block);
        }
        CHECK(status == kFull && c.free_pages() < 256 && blocks.size() == all / 256);
        if (again) CHECK_EQ(blocks.size(), given);
        given = uint32_t(blocks.size());
        // The last pages, one by one. Then nothing is left for anybody
        uint32_t rest = 0, tail = 0;
        CHECK_EQ(c.allocate(rest, 0x100000, kMemReserve), 0u);
        for (uint32_t at = rest; c.allocate(at, 0x1000, kMemCommit) == 0; at += 0x1000) ++tail;
        CHECK(c.free_pages() == 0 && tail == all % 256);
        CHECK(c.call("MmAllocateContiguousMemory", {1}) == 0 && c.call("ExAllocatePool", {8192}) == 0 && c.call("MmAllocateSystemMemory", {1, kPageReadWrite}) == 0);
        bool kept = true;
        for (const uint32_t b : blocks) kept &= c.word(b) == b && c.word(b + 0xFFFFC) == b;
        CHECK(kept);
        // Every other page of two blocks goes back. They serve every kind, and for the piece the pages between them move
        for (const uint32_t b : {blocks[3], blocks[4]}) for (uint32_t n = 0; n < 256; n += 2) CHECK_EQ(c.free(b + n * kPage, kPage, kMemDecommit), 0u);
        CHECK_EQ(c.free_pages(), 256u);
        const uint32_t piece = c.call("MmAllocateContiguousMemory", {0x80000}), pool = c.call("ExAllocatePool", {0x40000}), pages = c.call("MmAllocateSystemMemory", {0x40000, kPageReadWrite});
        CHECK(piece && pool && pages && c.free_pages() == 0);
        for (const uint32_t b : blocks) kept &= c.word(b + 0xFFFFC) == b && (b == blocks[3] || b == blocks[4] || c.word(b) == b);
        CHECK(kept);
        c.call("MmFreeContiguousMemory", {piece});
        c.call("ExFreePool", {pool});
        CHECK_EQ(c.call("MmFreeSystemMemory", {pages, 0x40000}), 64u);
        for (const uint32_t b : blocks) CHECK_EQ(c.free(b, 0, kMemRelease), 0u);
        CHECK_EQ(c.free(rest, 0, kMemRelease), 0u);
        CHECK_EQ(c.free_pages(), all);
    }
}

// The executable's range is reserved and committed when the title starts.
TEST_CASE(image) {
    xbox_test::XbeBuilder x;
    std::vector<uint8_t> imports(8);
    const uint32_t slot = 0x80000000 | 8;                       // DbgPrint
    std::memcpy(imports.data(), &slot, 4);
    x.section(".text", 0x11000, {0xC3}, xbox_test::kCode);
    x.section(".rdata", 0x12000, imports, xbox_test::kPreload);
    x.section(".data", 0x13000, {1, 2, 3, 4}, xbox_test::kWritable | xbox_test::kPreload, 0x20000);
    x.entry = 0x11000;
    x.imports = 0x12000;
    const std::vector<uint8_t> file = x.build();

    Title c;
    const uint32_t before = c.free_pages();
    loader::Target target;
    target.base = c.bridge.memory().base();
    target.map = [&](uint32_t address, uint32_t bytes) { return c.bridge.memory().map(address, bytes); };
    target.resolve = [&](uint32_t ordinal) { return c.bridge.exports().address(ordinal); };
    std::string error;
    CHECK(loader::Image::load(file, target, c.bridge.image(), &error));
    const uint32_t bytes = (c.bridge.image().xbe().image_size + 0xFFF) & ~0xFFFu, pages = bytes / kPage;
    CHECK(bytes >= 0x23000 && c.free_pages() == before - pages);
    const uint32_t information = c.memory(sizeof(MemoryInformation));
    CHECK_EQ(c.call("NtQueryVirtualMemory", {0x10000, information}), 0u);
    const MemoryInformation i = *c.k.ptr<MemoryInformation>(information);
    CHECK(i.BaseAddress == 0x10000 && i.AllocationBase == 0x10000 && i.RegionSize == bytes && i.State == kMemCommit && i.Protect == kPageReadWrite && i.Type == kMemPrivate);
    uint32_t base = 0x20000;
    CHECK_EQ(c.allocate(base, 0x1000, kMemReserve), uint32_t(kStatusConflictingAddresses));
    base = 0;
    CHECK(c.allocate(base, 0x1000, kMemReserve | kMemCommit) == 0 && base == 0x10000 + ((bytes + 0xFFFF) & ~0xFFFFu));

    const uint32_t statistics = c.memory(36);
    c.word(statistics) = 36;
    CHECK_EQ(c.call("MmQueryStatistics", {statistics}), 0u);
    CHECK(c.word(statistics + 32) == pages && c.word(statistics + 12) == (pages + 1) * kPage && c.word(statistics + 16) == bytes + 0x1000);
}

TEST_MAIN_BEGIN
    RUN(life_of_a_heap);
    RUN(out_of_ram);
    RUN(image);
TEST_MAIN_END
