// VirtualAlloc, heap and XMem. Compared with the real Windows; accesses that must fault are only checked through VirtualQuery.
#include "both.hpp"
#include "kernel/address_ranges.hpp"
#include <atomic>
#include <memory>
#include <random>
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

// What a renderer may read of the title's memory, and when.
TEST_CASE(held_memory) {
    using nue::legacy::xone::hold_memory;
    int calls = 0;
    const auto there = [&](uint64_t at, uint64_t bytes) { return hold_memory(reinterpret_cast<void*>(at), bytes, [&] { ++calls; }); };
    const uint64_t a = layer::VirtualAlloc(0, 0x40000, 0x3000, 4);
    CHECK(there(a, 0x40000));
    CHECK_EQ(layer::VirtualFree(a, 0x10000, 0x4000), 1);                    // the first pages go back, the rest stays
    CHECK(!there(a, 0x40000)); CHECK(!there(a + 0xFFFF, 2)); CHECK(there(a + 0x10000, 0x30000)); CHECK(!there(a - 16, 32));
    CHECK_EQ(layer::VirtualAlloc(a, 0x10000, 0x1000, 4), a);
    CHECK(there(a, 0x40000));
    uint32_t old = 0;
    CHECK_EQ(layer::VirtualProtect(a, 0x1000, 1, &old), 1);
    CHECK(!there(a, 1)); CHECK(there(a + 0x1000, 1));
    CHECK_EQ(layer::VirtualFree(a, 0, 0x8000), 1);
    CHECK(!there(a, 1)); CHECK(!there(a + 0x3FFFF, 1));
    const uint64_t b = layer::VirtualAlloc(a + 0x10000, 0x10000, 0x3000, 4);        // somebody else in the middle of it
    if (b) { CHECK(!there(a + 0xFFFF, 1)); CHECK(there(b, 0x10000)); CHECK(!there(b, 0x10001)); CHECK(!there(b + 0x10000, 1)); layer::VirtualFree(b, 0, 0x8000); }
    CHECK(there(reinterpret_cast<uint64_t>(&calls), sizeof calls));         // not from VirtualAlloc
    CHECK_EQ(calls, b ? 6 : 5);
}

// While somebody reads, only who takes away what is being read waits.
TEST_CASE(held_memory_and_others) {
    using nue::legacy::xone::hold_memory;
    using namespace std::chrono_literals;
    const uint64_t a = layer::VirtualAlloc(0, 0x20000, 0x3000, 4), other = layer::VirtualAlloc(0, 0x20000, 0x3000, 4);
    const auto soon = [](const std::atomic<bool>& done) { for (int i = 0; i < 400 && !done; ++i) std::this_thread::sleep_for(5ms); return done.load(); };
    std::atomic<bool> unrelated{false}, freed{false}, protected_{false};
    std::thread one, two, three;
    CHECK(hold_memory(reinterpret_cast<void*>(a), 0x10000, [&] {
        one = std::thread([&] {
            const uint64_t b = layer::VirtualAlloc(0, 0x10000, 0x3000, 4);
            layer::MemoryBasicInformation info{};
            uint32_t old = 0;
            layer::VirtualQuery(a, &info, sizeof info);
            layer::VirtualProtect(a, 0x1000, 2, &old);                      // still readable
            layer::VirtualProtect(a, 0x1000, 4, &old);
            layer::VirtualFree(a + 0x10000, 0x10000, 0x4000);               // beside it
            layer::VirtualFree(b, 0, 0x8000);
            unrelated = true;
        });
        CHECK(soon(unrelated));
        two = std::thread([&] { uint32_t old = 0; layer::VirtualProtect(a + 0xF000, 0x1000, 1, &old); protected_ = true; });
        three = std::thread([&] { layer::VirtualFree(a, 0, 0x8000); freed = true; });
        std::this_thread::sleep_for(50ms);
        CHECK(!freed); CHECK(!protected_);
        CHECK(hold_memory(reinterpret_cast<void*>(a), 0x1000, [] {}));      // one inside the other, with somebody waiting
        CHECK_EQ(reinterpret_cast<volatile uint8_t*>(a)[0xFFFF], 0);
    }));
    one.join(); two.join(); three.join();
    CHECK(freed); CHECK(protected_);
    CHECK(!hold_memory(reinterpret_cast<void*>(a), 1, [] {}));

    struct Stop {};                                                         // an exception ends it too
    bool caught = false;
    try { hold_memory(reinterpret_cast<void*>(other), 0x20000, [] { throw Stop{}; }); } catch (const Stop&) { caught = true; }
    CHECK(caught);
    CHECK_EQ(layer::VirtualFree(other, 0, 0x8000), 1);
}

// A thread that the layer has not seen gets its stack when its first error is set: that must not wait for the memory call that failed.
TEST_CASE(first_error_of_a_thread) {
    for (int i = 0; i < 64; ++i) layer::VirtualFree(layer::VirtualAlloc(0, 1 << 20, 0x3000, 4), 0, 0x8000);        // so that stacks land where memory was given back
    uint32_t errors[3]{};
    std::thread([&] { layer::VirtualFree(0x10000, 0, 0x8000); errors[0] = layer::GetLastError(); }).join();
    std::thread([&] { uint32_t old = 0; layer::VirtualProtect(0x10000, 0x1000, 4, &old); errors[1] = layer::GetLastError(); }).join();
    std::thread([&] { layer::VirtualAlloc(0x10000, 0x1000, 0x1000, 4); errors[2] = layer::GetLastError(); }).join();
    for (uint32_t e : errors) CHECK_EQ(e, 487u);                            // ERROR_INVALID_ADDRESS
}

// The sets of addresses against one bit per unit.
TEST_CASE(address_ranges) {
    constexpr uint64_t kUnit = 4096, kUnits = 256, kBase = 0x7000'0000'0000;       // 16 granules of 64 KiB
    const auto set = std::make_unique<layer::AskedRanges>();
    std::vector<bool> bits(kUnits);
    std::mt19937 random(5);
    int wrong = 0;
    for (int i = 0; i < 20000; ++i) {
        const uint64_t a = random() % kUnits, b = a + 1 + random() % std::min<uint64_t>(kUnits - a, i % 3 ? 12 : 120);
        const bool add = random() % 2;
        if (add) set->add(kBase + a * kUnit, kBase + b * kUnit); else set->remove(kBase + a * kUnit, kBase + b * kUnit);
        for (uint64_t u = a; u < b; ++u) bits[u] = add;
        const uint64_t c = random() % kUnits, d = c + 1 + random() % (kUnits - c);
        const auto any = [&](uint64_t from, uint64_t to) { for (uint64_t u = from; u < to; ++u) if (bits[u]) return true; return false; };
        wrong += set->touches(kBase + c * kUnit, kBase + d * kUnit) != any(c, d);
        wrong += set->perhaps(kBase + c * kUnit, kBase + d * kUnit) != any(c / 16 * 16, (d + 15) / 16 * 16);
    }
    CHECK_EQ(wrong, 0);
}

// A renderer that reads the same bytes again and again does not keep the title from giving them back.
TEST_CASE(held_memory_again_and_again) {
    using nue::legacy::xone::hold_memory;
    const uint64_t a = layer::VirtualAlloc(0, 0x10000, 0x3000, 4);
    std::atomic<bool> end{false};
    std::atomic<uint64_t> times{0};
    std::vector<std::thread> readers;
    for (int i = 0; i < 3; ++i) readers.emplace_back([&] {
        while (!end) hold_memory(reinterpret_cast<void*>(a), 0x10000, [&] { ++times; const auto t = std::chrono::steady_clock::now(); while (std::chrono::steady_clock::now() - t < std::chrono::microseconds(200)) {} });
    });
    while (times < 50) std::this_thread::yield();
    const auto t = std::chrono::steady_clock::now();
    CHECK_EQ(layer::VirtualFree(a, 0, 0x8000), 1);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    std::printf("  VirtualFree between three readers: %.2f ms\n", ms);
    CHECK(ms < 200);
    end = true;
    for (auto& r : readers) r.join();
}

// Addresses that VirtualFree gave back and that the heap or XMem hand out again are there, and the end of a region that is not a multiple of 64 KiB is not.
TEST_CASE(held_memory_reused) {
    using nue::legacy::xone::hold_memory;
    const auto there = [](const void* at, uint64_t bytes) { return hold_memory(at, bytes, [] {}); };
    std::vector<uint64_t> gone;
    for (int i = 0; i < 64; ++i) gone.push_back(layer::VirtualAlloc(0, 4 << 20, 0x3000, 4));
    for (uint64_t g : gone) layer::VirtualFree(g, 0, 0x8000);
    std::vector<void*> xmem, heap;
    int absent = 0, again = 0;
    const auto look = [&](void* p, uint64_t bytes) {
        absent += !there(p, bytes);
        for (uint64_t g : gone) again += reinterpret_cast<uint64_t>(p) < g + (4 << 20) && reinterpret_cast<uint64_t>(p) + bytes > g;
    };
    for (int i = 0; i < 32; ++i) { xmem.push_back(layer::XMemAllocDefault(3 << 20, 0)); look(xmem.back(), 3 << 20); }
    for (int i = 0; i < 32; ++i) { heap.push_back(layer::HeapAlloc(layer::GetProcessHeap(), 0, 2 << 20)); look(heap.back(), 2 << 20); }
    for (int i = 0; i < 4096; ++i) { heap.push_back(layer::HeapAlloc(layer::GetProcessHeap(), 0, 300)); look(heap.back(), 300); }
    std::printf("  %d blocks on addresses that were given back, %d of all not there\n", again, absent);
    CHECK_EQ(absent, 0);
    for (void* p : xmem) layer::XMemFreeDefault(p, 0);
    for (void* p : heap) layer::HeapFree(layer::GetProcessHeap(), 0, p);

    const uint64_t small = layer::VirtualAlloc(0, 0x1000, 0x3000, 4);
    CHECK(there(reinterpret_cast<void*>(small), 0x1000)); CHECK(!there(reinterpret_cast<void*>(small), 0x1001)); CHECK(!there(reinterpret_cast<void*>(small + 0x8000), 1));
    layer::VirtualFree(small, 0, 0x8000);
}

TEST_MAIN_BEGIN
    RUN(address_ranges);
    RUN(first_error_of_a_thread);
    layer::simulate_host_page(16384);                       // an ARM64 device with 16 KiB pages under a title that counts on 4
    COMPARE(pages);
    RUN(xmem);
    RUN(held_memory);
    RUN(held_memory_and_others);
    RUN(held_memory_again_and_again);
    RUN(held_memory_reused);
    layer::simulate_host_page(0);
    COMPARE(pages);
    COMPARE(heap);
    RUN(xmem);
    RUN(held_memory);
    RUN(held_memory_and_others);
    RUN(held_memory_again_and_again);
    RUN(held_memory_reused);
TEST_MAIN_END
