// Atomic operations, alone and with four threads. exclusives.cpp compiles this for a processor that has only ldxr and stxr, atomics.cpp for one with the instructions of
// ARMv8.1 as well (cas, swp, ldadd and the like).
namespace {

template <class T> void add(Sum& s, T v) { s.add(uint64_t(int64_t(v))); }
template <class T> NOINLINE void all_of(T* at, T v, Sum& s) {                           // the order that is asked for makes other instructions, not other results
    add(s, __atomic_exchange_n(at, v, __ATOMIC_ACQ_REL));
    add(s, __atomic_fetch_add(at, T(v + 3), __ATOMIC_RELAXED));
    add(s, __atomic_fetch_sub(at, v, __ATOMIC_ACQUIRE));
    add(s, __atomic_fetch_or(at, T(0x55), __ATOMIC_RELEASE));
    add(s, __atomic_fetch_and(at, T(~v), __ATOMIC_SEQ_CST));
    add(s, __atomic_fetch_xor(at, T(v * 5), __ATOMIC_ACQ_REL));
    add(s, __atomic_add_fetch(at, T(1), __ATOMIC_SEQ_CST));
    add(s, __atomic_fetch_min(at, T(v / 2), __ATOMIC_RELAXED));
    add(s, __atomic_fetch_max(at, T(v / 3), __ATOMIC_SEQ_CST));
    T expected = T(v + 1);
    const bool first = __atomic_compare_exchange_n(at, &expected, v, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);    // when it was not there, `expected` is what was
    const bool second = __atomic_compare_exchange_n(at, &expected, T(v ^ 9), false, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
    add(s, first);
    add(s, second);
    add(s, expected);
    __atomic_store_n(at, T(__atomic_load_n(at, __ATOMIC_ACQUIRE) + 7), __ATOMIC_RELEASE);
    add(s, __atomic_load_n(at, __ATOMIC_SEQ_CST));
    __atomic_store_n(at, T(__atomic_load_n(at, __ATOMIC_RELAXED) - 5), __ATOMIC_SEQ_CST);
}

// 128 bits at once: two registers. This machine's compiler wants a library for it, so here a lock does.
using Wide = unsigned __int128;
#if defined(SUBJECT_GUEST)
bool swap_wide(Wide* at, Wide* expected, Wide v) { return __atomic_compare_exchange_n(at, expected, v, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE); }
#else
bool g_lock;
bool swap_wide(Wide* at, Wide* expected, Wide v) {
    while (__atomic_test_and_set(&g_lock, __ATOMIC_ACQUIRE)) {}
    const bool same = *at == *expected;
    if (same) *at = v;
    else *expected = *at;
    __atomic_clear(&g_lock, __ATOMIC_RELEASE);
    return same;
}
#endif

struct Shared {
    uint32_t counter = 0, by_swaps = 0, locked = 0, next = 0, serving = 0, turns = 0;
    uint64_t bits = 0, guarded = 0, also_guarded = 0, in_turn = 0;
    alignas(16) Wide wide = 0;
    uint32_t most = 0;
};
constexpr uint32_t kThreads = 4, kTimes = 5000;
NOINLINE void lock(uint32_t* at) {
    for (;;) {
        uint32_t none = 0;
        if (__atomic_compare_exchange_n(at, &none, 1, true, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
        while (__atomic_load_n(at, __ATOMIC_RELAXED)) {}
    }
}
void work(void* user, uint32_t number) {
    Shared& s = *static_cast<Shared*>(user);
    for (uint32_t n = 0; n < kTimes; ++n) {
        __atomic_fetch_add(&s.counter, number + 1, __ATOMIC_RELAXED);
        uint32_t v = __atomic_load_n(&s.by_swaps, __ATOMIC_RELAXED);
        while (!__atomic_compare_exchange_n(&s.by_swaps, &v, v + 1, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        lock(&s.locked);                                                                // two numbers that nobody may see apart
        s.guarded += n;
        s.also_guarded += 2;
        __atomic_store_n(&s.locked, 0, __ATOMIC_RELEASE);
        Wide w = 0;
        while (!swap_wide(&s.wide, &w, w + (Wide(1) << 64) + 0xFFFFFFFFFFFFFFFF)) {}    // the lower half carries into the upper one
        uint32_t most = __atomic_load_n(&s.most, __ATOMIC_RELAXED);
        const uint32_t mine = n * 7 + number;
        while (mine > most && !__atomic_compare_exchange_n(&s.most, &most, mine, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        __atomic_fetch_xor(&s.bits, uint64_t(n * 2654435761u) << (number * 8), __ATOMIC_ACQ_REL);
    }
    for (uint32_t n = 0; n < 50; ++n) {                                                 // one after the other, by numbers
        const uint32_t ticket = __atomic_fetch_add(&s.next, 1, __ATOMIC_RELAXED);
        while (__atomic_load_n(&s.serving, __ATOMIC_ACQUIRE) != ticket) {}
        s.in_turn = s.in_turn * 31 + ticket;
        ++s.turns;
        __atomic_store_n(&s.serving, ticket + 1, __ATOMIC_RELEASE);
    }
}

}  // namespace

SUBJECT(ATOMICS) {
    Sum b, h, w, x, wide;
    uint8_t u8 = 1;
    int8_t s8 = 2;
    uint16_t u16 = 3;
    int16_t s16 = 4;
    uint32_t u32 = 5;
    int32_t s32 = 6;
    uint64_t u64 = 7;
    int64_t s64 = 8;
    Random random(23);
    for (int n = 0; n < 40; ++n) {
        const uint64_t v = n < 4 ? uint64_t(n) : random.next64();
        all_of<uint8_t>(&u8, uint8_t(v), b);
        all_of<int8_t>(&s8, int8_t(v & 0x1F), b);
        all_of<uint16_t>(&u16, uint16_t(v), h);
        all_of<int16_t>(&s16, int16_t(v & 0x1FFF), h);
        all_of<uint32_t>(&u32, uint32_t(v), w);
        all_of<int32_t>(&s32, int32_t(v & 0x1FFFFFF), w);
        all_of<uint64_t>(&u64, v, x);
        all_of<int64_t>(&s64, int64_t(v & 0x1FFFFFFFFFFFFFF), x);
    }
    say("bytes %lx, halves %lx, words %lx, doubles %lx\n", b.value, h.value, w.value, x.value);
    alignas(16) Wide place = Wide(5) << 64 | 6;
    Wide expected = 1;
    const bool wrong = swap_wide(&place, &expected, 9), right = swap_wide(&place, &expected, expected + (Wide(1) << 100));
    say("%d %d %lx %lx\n", int32_t(wrong), int32_t(right), uint64_t(place >> 64), uint64_t(place));
    static Shared s;
    run_threads(&work, &s, kThreads);
    say("threads: %u %u, %lu %lu, %lx %lx\n", s.counter, s.by_swaps, s.guarded, s.also_guarded, uint64_t(s.wide >> 64), uint64_t(s.wide));
    say("%lx %u, %u in turn %lx\n", s.bits, s.most, s.turns, s.in_turn);
}
