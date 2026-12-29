// Exclusives and the atomics of ARMv8.1 as the helpers that recompiled code calls: what one thread sees, and that nothing is lost between several.
#include "nue_legacy/arm/a64/atomic.h"
#include "nue_legacy/arm/a64/memory.h"
#include "nue_test.h"

#include <thread>
#include <vector>

using namespace nue::legacy::arm;

static uint64_t address(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }

TEST_CASE(plain) {
    alignas(16) uint8_t bytes[64] = {};
    const uint64_t a = address(bytes);
    a64_store<uint32_t>(a + 5, 0x11223344);                                         // the guest does not align
    CHECK(bytes[5] == 0x44 && bytes[8] == 0x11);
    CHECK_EQ(a64_load<uint64_t>(a + 2), 0x0011223344000000u);
    const unsigned __int128 v = a64_pair(uint64_t(1), uint64_t(2));
    a64_store128(a + 17, v);
    CHECK(bytes[17] == 1 && bytes[25] == 2);
    CHECK(a64_load128(a + 17) == v);
    CHECK_EQ(a64_pair(1u, 2u), 0x200000001u);
    a64_store_ordered<uint16_t>(a, 7);
    CHECK_EQ(a64_load_ordered<uint16_t>(a), 7u);
    CHECK_EQ(a64_load_acquire<uint8_t>(a), 7u);
}

template <class T> static void exclusives(T other) {
    static A64Context c;
    alignas(16) T memory[2] = {T(5), T(6)};
    const uint64_t a = address(memory);
    c.exclusive_bytes = 0;
    CHECK_EQ(a64_store_exclusive<T>(c, a, T(9)), 1u);                               // nothing was reserved
    CHECK(memory[0] == 5);
    CHECK((a64_load_exclusive<T>(c, a) == 5));
    CHECK_EQ(a64_store_exclusive<T>(c, a, other), 0u);
    CHECK(memory[0] == other);
    CHECK_EQ(a64_store_exclusive<T>(c, a, T(1)), 1u);                               // one load, one store
    CHECK(memory[0] == other);
    CHECK((a64_load_exclusive<T, __ATOMIC_RELAXED>(c, a) == other));
    CHECK_EQ((a64_store_exclusive<T, __ATOMIC_RELAXED>(c, a + sizeof(T), T(1))), 1u);     // elsewhere: refused, and the reservation is gone
    CHECK_EQ(a64_store_exclusive<T>(c, a, T(1)), 1u);
    CHECK(memory[0] == other && memory[1] == 6);
    a64_load_exclusive<T>(c, a);
    memory[0] = T(7);                                                               // somebody else wrote
    CHECK_EQ(a64_store_exclusive<T>(c, a, T(1)), 1u);
    CHECK(memory[0] == 7);
    if constexpr (sizeof(T) >= 2 && sizeof(T) <= 8) {                               // another width at the same place
        a64_load_exclusive<T>(c, a);
        CHECK_EQ(a64_store_exclusive<uint8_t>(c, a, 1), 1u);
        CHECK(memory[0] == 7);
    }
}
TEST_CASE(exclusive) {
    exclusives<uint8_t>(0xFE);
    exclusives<uint16_t>(0xFEDC);
    exclusives<uint32_t>(0xFEDCBA98);
    exclusives<uint64_t>(0xFEDCBA9876543210);
    exclusives<unsigned __int128>(a64_pair(uint64_t(0xFEDCBA9876543210), uint64_t(0x0123456789ABCDEF)));
}

template <class T> static void one_access() {
    using S = std::make_signed_t<T>;
    static const uint64_t kValues[] = {0, 1, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, ~0ull, 0x5555555555555555};
    alignas(8) T memory = 0;
    const uint64_t a = address(&memory);
    for (const uint64_t x : kValues) for (const uint64_t y : kValues) {
        const T was = T(x), v = T(y);
        const auto is = [&](T answer, T now) { CHECK_EQ(answer, was); CHECK_EQ(memory, now); memory = was; };
        memory = was;
        is(a64_fetch_add<T>(a, v), T(was + v));
        is((a64_fetch_clear<T, __ATOMIC_RELAXED>(a, v)), T(was & ~v));
        is(a64_fetch_xor<T>(a, v), T(was ^ v));
        is(a64_fetch_set<T>(a, v), T(was | v));
        is((a64_fetch_smax<T, __ATOMIC_RELAXED>(a, v)), S(was) > S(v) ? was : v);
        is(a64_fetch_smin<T>(a, v), S(was) < S(v) ? was : v);
        is(a64_fetch_umax<T>(a, v), was > v ? was : v);
        is(a64_fetch_umin<T>(a, v), was < v ? was : v);
        is(a64_swap<T>(a, v), v);
        is(a64_compare_swap<T>(a, was, v), v);
        is(a64_compare_swap<T>(a, T(was + 1), v), was);
    }
}
TEST_CASE(atomics) {
    one_access<uint8_t>();
    one_access<uint16_t>();
    one_access<uint32_t>();
    one_access<uint64_t>();
    alignas(16) unsigned __int128 pair = a64_pair(uint64_t(1), uint64_t(2));
    const unsigned __int128 next = a64_pair(uint64_t(3), uint64_t(4));
    CHECK((a64_compare_swap<unsigned __int128>(address(&pair), next, 0) == a64_pair(uint64_t(1), uint64_t(2)) && pair == a64_pair(uint64_t(1), uint64_t(2))));
    CHECK((a64_compare_swap<unsigned __int128>(address(&pair), pair, next) == a64_pair(uint64_t(1), uint64_t(2)) && pair == next));
}

TEST_CASE(between_threads) {
    static uint64_t most, least = ~0ull;
    static uint32_t counter;
    alignas(16) static unsigned __int128 pair;
    std::vector<std::thread> threads;
    for (uint64_t i = 0; i < 4; ++i) threads.emplace_back([i] {
        A64Context c{};
        for (uint64_t k = 0; k < 50000; ++k) {
            a64_fetch_umax<uint64_t>(address(&most), k * 4 + i);
            a64_fetch_umin<uint64_t>(address(&least), 1000000 - (k * 4 + i));
            while (a64_store_exclusive<uint32_t>(c, address(&counter), a64_load_exclusive<uint32_t>(c, address(&counter)) + 1)) {}
            unsigned __int128 v;
            do v = a64_load_exclusive<unsigned __int128, __ATOMIC_RELAXED>(c, address(&pair));
            while (a64_store_exclusive<unsigned __int128, __ATOMIC_RELAXED>(c, address(&pair), v + a64_pair(uint64_t(1), uint64_t(3))));
        }
    });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(most, 199999u);
    CHECK_EQ(least, 800001u);
    CHECK_EQ(counter, 200000u);
    CHECK(pair == a64_pair(uint64_t(200000), uint64_t(600000)));
}

TEST_MAIN_BEGIN
RUN(plain);
RUN(exclusive);
RUN(atomics);
RUN(between_threads);
TEST_MAIN_END
