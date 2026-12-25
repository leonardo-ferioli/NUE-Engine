// VirtualAlloc, heap and XMem. Compared with the real Windows; accesses that must fault are only checked through VirtualQuery.
#include "both.hpp"
using namespace both;

template <class S> void pages(Log& log) {
    using Info = layer::MemoryBasicInformation;
    const auto query = [&](const char* what, uint64_t base, uint64_t offset) {
        Info i{};
        const uint64_t n = S::VirtualQuery(base + offset, &i, sizeof i);
        Line{log, "%s: %llu base +%llx region %d size %llx state %x protect %x was %x type %x", what, (unsigned long long)n, (unsigned long long)(i.base - base), i.allocation_base == base,
             (unsigned long long)i.size, i.state, i.protect, i.allocation_protect, i.type};
    };
    const uint64_t a = S::VirtualAlloc(nullptr, 0x25001, MEM_RESERVE, PAGE_READWRITE);
    Line{log, "aligned %d", a && !(a & 0xFFFF)};
    query("reserved", a, 0);
    Line{log, "commit at +%llx", (unsigned long long)(S::VirtualAlloc(a + 0x3010, 0x1000, MEM_COMMIT, PAGE_READWRITE) - a)};       // touches two pages
    query("before", a, 0);
    query("committed", a, 0x4000);
    query("after", a, 0x5000);
    uint8_t sum = 0;
    for (int i = 0; i < 0x2000; ++i) sum |= reinterpret_cast<uint8_t*>(a + 0x3000)[i];
    Line{log, "zeros %u", sum};
    std::memset(reinterpret_cast<void*>(a + 0x3000), 0xAB, 0x2000);
    uint32_t old = 0;
    Line{log, "protect %u, was %x", failed<S>(S::VirtualProtect(a + 0x3000, 0x1000, PAGE_READONLY, &old)), old};
    query("read only", a, 0x3000);
    query("still writable", a, 0x4000);
    Line{log, "protect what is not committed %u", failed<S>(S::VirtualProtect(a + 0x4000, 0x2000, PAGE_READONLY, &old))};
    Line{log, "bad protection %u", failed<S>(S::VirtualProtect(a + 0x3000, 0x1000, 0x3, &old))};
    Line{log, "commit again changes the protection %d", S::VirtualAlloc(a + 0x3000, 0x1000, MEM_COMMIT, PAGE_READWRITE) == a + 0x3000};
    Line{log, "and keeps the contents %x", reinterpret_cast<uint8_t*>(a + 0x3000)[5]};
    Line{log, "decommit %u", failed<S>(S::VirtualFree(a + 0x3000, 0x1000, MEM_DECOMMIT))};
    query("decommitted", a, 0x3000);
    S::VirtualAlloc(a + 0x3000, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    Line{log, "zeros again %x, neighbour %x", reinterpret_cast<uint8_t*>(a + 0x3000)[5], reinterpret_cast<uint8_t*>(a + 0x4000)[5]};
    Line{log, "commit outside %d error %u", S::VirtualAlloc(a + 0x25000, 0x2000, MEM_COMMIT, PAGE_READWRITE) != 0, (unsigned)S::GetLastError()};
    Line{log, "reserve what is taken %d error %u", S::VirtualAlloc(a, 0x1000, MEM_RESERVE, PAGE_READWRITE) != 0, (unsigned)S::GetLastError()};
    Line{log, "release with a size %u", failed<S>(S::VirtualFree(a, 0x1000, MEM_RELEASE))};
    Line{log, "release the middle %u", failed<S>(S::VirtualFree(a + 0x10000, 0, MEM_RELEASE))};
    Line{log, "decommit all %u", failed<S>(S::VirtualFree(a, 0, MEM_DECOMMIT))};
    query("all reserved", a, 0x4000);
    Line{log, "release %u", failed<S>(S::VirtualFree(a, 0, MEM_RELEASE))};
    Line{log, "release twice %u", failed<S>(S::VirtualFree(a, 0, MEM_RELEASE))};
    const uint64_t b = S::VirtualAlloc(a + 0x1234, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);        // the place is free now
    Line{log, "asked place %d", b == a};
    query("rounded", a, 0);
    S::VirtualFree(b, 0, MEM_RELEASE);
    const uint64_t t = S::VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
    query("commit alone reserves", t, 0);
    S::VirtualFree(t, 0, MEM_RELEASE);
    Line{log, "size 0: %d error %u", S::VirtualAlloc(nullptr, 0, MEM_RESERVE, PAGE_READWRITE) != 0, (unsigned)S::GetLastError()};
    Line{log, "protection 0: %d error %u", S::VirtualAlloc(nullptr, 0x1000, MEM_RESERVE, 0) != 0, (unsigned)S::GetLastError()};
    Line{log, "no type: %d error %u", S::VirtualAlloc(nullptr, 0x1000, 0, PAGE_READWRITE) != 0, (unsigned)S::GetLastError()};
    Line{log, "bad free type %u", failed<S>(S::VirtualFree(nullptr, 0, 0x1))};
}

template <class S> void heap(Log& log) {
    const uint64_t h = S::GetProcessHeap();
    auto* p = reinterpret_cast<uint8_t*>(S::HeapAlloc(h, 8, 100));
    unsigned sum = 0;
    for (int i = 0; i < 100; ++i) sum += p[i];
    Line{log, "zeros %u aligned %d size %llu", sum, !(uint64_t(p) & 15), (unsigned long long)S::HeapSize(h, 0, p)};
    std::memset(p, 7, 100);
    p = reinterpret_cast<uint8_t*>(S::HeapReAlloc(h, 8, p, 5000));
    for (int i = 0; i < 5000; ++i) sum += p[i];
    Line{log, "grown %u size %llu", sum, (unsigned long long)S::HeapSize(h, 0, p)};
    Line{log, "free %u, free of null %u", (unsigned)S::HeapFree(h, 0, p) & 1, (unsigned)S::HeapFree(h, 0, nullptr) & 1};
    p = reinterpret_cast<uint8_t*>(S::HeapAlloc(h, 0, 0));
    Line{log, "empty block %d size %llu", p != nullptr, (unsigned long long)S::HeapSize(h, 0, p)};
    S::HeapFree(h, 0, p);
}

// What only the console has.
static int g_hook_calls;
static void* hook_alloc(uint64_t bytes, uint64_t attributes) { ++g_hook_calls; return layer::XMemAllocDefault(bytes, attributes); }
static void hook_free(void* p, uint64_t attributes) { --g_hook_calls; layer::XMemFreeDefault(p, attributes); }
TEST_CASE(xmem) {
    X64Context& c = current();
    for (uint64_t shift : {0ull, 4ull, 7ull, 12ull, 16ull, 21ull}) {
        const uint64_t attributes = shift << 24 | 5ull << 29;
        void* p = layer::XMemAlloc(c, 100, attributes);
        CHECK(p && !(uint64_t(p) & ((1ull << shift) - 1)) && !(uint64_t(p) & 15));
        std::memset(p, 1, 100);
        layer::XMemFree(c, p, attributes);
    }
    layer::XMemSetAllocationHooks(host<&hook_alloc>("hook"), host<&hook_free>("hook"));
    void* p = layer::XMemAlloc(c, 10, 0);
    CHECK_EQ(g_hook_calls, 1);
    layer::XMemFree(c, p, 0);
    CHECK_EQ(g_hook_calls, 0);
    layer::XMemSetAllocationHooks(0, 0);
    // The console's own bits in VirtualAlloc: graphics memory (0x10000000), large pages and GPU access in the protection.
    for (const auto& [type, protection] : {std::pair<uint32_t, uint32_t>{0x30002000 | 0x1000, 0x10004}, {0x30002000 | 0x1000, 0x30004}, {0x101000, 0x20204}, {0x3000 | 0x80000000, 4}}) {
        const uint64_t a = layer::VirtualAlloc(0, 0x410000, type, protection);
        CHECK(a != 0);
        if (type & 0x80000000) CHECK_EQ(a & 0x3FFFFF, 0u);
        if (a) { std::memset(reinterpret_cast<void*>(a), 1, 0x410000); CHECK_EQ(layer::VirtualFree(a, 0, 0x8000), 1); }
    }
    struct { uint32_t length, reserved; uint64_t rest[8]; } status{72, 0, {}};
    CHECK_EQ(layer::TitleMemoryStatus(&status), 1);
    CHECK_EQ(status.rest[0] + status.rest[1], status.rest[2]);
}

TEST_MAIN_BEGIN
    layer::simulate_host_page(16384);                       // an ARM64 device with 16 KiB pages under a title that counts on 4
    COMPARE(pages);
    RUN(xmem);
    layer::simulate_host_page(0);
    COMPARE(pages);
    COMPARE(heap);
    RUN(xmem);
TEST_MAIN_END
