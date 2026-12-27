// The helpers of x64_atomic.h and x64_string.h by themselves, on every host and without the recompiler: what the instruction cases (instructions/cases_atomic.cpp and
// cases_string.cpp) cannot show. Several threads at once, addresses that are not aligned, bit offsets outside the operand, comparisons that hold, the order in which other
// threads see things, copies that overlap by any distance, addresses of 32 bits.
#include "nue_test.h"
#include "support/host.hpp"

#include "nue/vm.h"

#include <atomic>
#include <thread>
#include <vector>

using nue::x64test::Trap;

static constexpr uint32_t kAll = X64_F_CF | X64_F_PF | X64_F_AF | X64_F_ZF | X64_F_SF | X64_F_OF;
static constexpr int kThreads = 8;

static uint64_t address_of(const void* p) { return reinterpret_cast<uint64_t>(p); }
struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state * 0x2545F4914F6CDD1Dull; }
};
static void random_flags(X64Context& c, uint64_t v) { x64_set_flags_word(c, v & kAll); }

// What a title does to talk to another thread: X64_LOAD and X64_STORE. On x86 those are plain accesses, which the processor keeps in order; the fences without an instruction
// make the compiler keep it too, so that what is tested is the helpers in between.
static uint32_t load(uint64_t address) {
    const uint32_t v = X64_LOAD(uint32_t, address);
    std::atomic_signal_fence(std::memory_order_seq_cst);
    return v;
}
static void store(uint64_t address, uint32_t v) {
    std::atomic_signal_fence(std::memory_order_seq_cst);
    X64_STORE(uint32_t, address, v);
}

// `work(context, number)` on `count` threads that start together.
template <class F> static void on_threads(int count, F work) {
    std::atomic<int> ready{0};
    std::vector<std::thread> all;
    for (int i = 0; i < count; ++i)
        all.emplace_back([&, i] {
            ready.fetch_add(1);
            while (ready.load() < count) std::this_thread::yield();
            X64Context c{};
            work(c, i);
        });
    for (std::thread& t : all) t.join();
}

// ---------------------------------------------------------------------------------------------------- one thread: results and flags
// Every locked instruction against the plain one of x64_flags.h: the same result, the same flags, and no other byte touched, at every offset in a line.
template <class T> static void locked_like_plain() {
    static const struct { const char* name; void (*locked)(X64Context&, uint64_t, T); T (*plain)(X64Context&, T, T); } kOps[] = {
        {"add", [](X64Context& c, uint64_t m, T v) { x64_lock_add<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_add<T>(c, a, v, kAll); }},
        {"adc", [](X64Context& c, uint64_t m, T v) { x64_lock_adc<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_adc<T>(c, a, v, kAll); }},
        {"sub", [](X64Context& c, uint64_t m, T v) { x64_lock_sub<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_sub<T>(c, a, v, kAll); }},
        {"sbb", [](X64Context& c, uint64_t m, T v) { x64_lock_sbb<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_sbb<T>(c, a, v, kAll); }},
        {"and", [](X64Context& c, uint64_t m, T v) { x64_lock_and<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_and<T>(c, a, v, kAll); }},
        {"or", [](X64Context& c, uint64_t m, T v) { x64_lock_or<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_or<T>(c, a, v, kAll); }},
        {"xor", [](X64Context& c, uint64_t m, T v) { x64_lock_xor<T>(c, m, v, kAll); }, [](X64Context& c, T a, T v) { return x64_xor<T>(c, a, v, kAll); }},
        {"inc", [](X64Context& c, uint64_t m, T) { x64_lock_inc<T>(c, m, kAll); }, [](X64Context& c, T a, T) { return x64_inc<T>(c, a, kAll); }},
        {"dec", [](X64Context& c, uint64_t m, T) { x64_lock_dec<T>(c, m, kAll); }, [](X64Context& c, T a, T) { return x64_dec<T>(c, a, kAll); }},
        {"neg", [](X64Context& c, uint64_t m, T) { x64_lock_neg<T>(c, m, kAll); }, [](X64Context& c, T a, T) { return x64_neg<T>(c, a, kAll); }},
        {"not", [](X64Context& c, uint64_t m, T) { x64_lock_not<T>(c, m, kAll); }, [](X64Context&, T a, T) { return T(~a); }},
        {"xchg", [](X64Context& c, uint64_t m, T v) { c.r[X64_RDX] = x64_lock_xchg<T>(c, m, v); }, [](X64Context& c, T a, T v) { c.r[X64_RDX] = a; return v; }},
        {"xadd", [](X64Context& c, uint64_t m, T v) { c.r[X64_RDX] = x64_lock_xadd<T>(c, m, v, kAll); },
                 [](X64Context& c, T a, T v) { c.r[X64_RDX] = a; return x64_add<T>(c, a, v, kAll); }},
    };
    Random random;
    alignas(64) uint8_t memory[128], expected[128];
    for (const auto& op : kOps) {
        int wrong = 0;
        for (unsigned round = 0; round < 640; ++round) {
            unsigned offset = round % 64;
            if (!X64_ATOMICS_NEED_ALIGNMENT && offset + sizeof(T) > 64) offset = unsigned(64 - sizeof(T));       // x86 across two lines: slow, and the system may object
            for (uint8_t& b : memory) b = uint8_t(random.next() >> 56);
            std::memcpy(expected, memory, sizeof memory);
            const T v = round % 5 == 0 ? T(~T(0)) : round % 5 == 1 ? T(0) : T(random.next());
            T old;
            std::memcpy(&old, memory + offset, sizeof old);
            X64Context a{}, b{};
            random_flags(a, random.next());
            b = a;
            const T result = op.plain(a, old, v);
            std::memcpy(expected + offset, &result, sizeof result);
            op.locked(b, address_of(memory + offset), v);
            if (std::memcmp(memory, expected, sizeof memory) != 0 || x64_flags_word(a) != x64_flags_word(b) || a.r[X64_RDX] != b.r[X64_RDX]) ++wrong;
        }
        if (wrong) std::printf("    lock %s, %zu bytes: %d of 640 wrong\n", op.name, sizeof(T), wrong);
        CHECK_EQ(wrong, 0);
    }
}
TEST_CASE(arithmetic) {
    locked_like_plain<uint8_t>();
    locked_like_plain<uint16_t>();
    locked_like_plain<uint32_t>();
    locked_like_plain<uint64_t>();
}

// The way hosts that need alignment go, here on all of them: inside 8 bytes, inside 16, across 16, across two lines.
template <class T> static void any_address() {
    Random random;
    alignas(64) uint8_t memory[192], expected[192];
    X64Context c{};
    int wrong = 0;
    for (unsigned offset = 0; offset < 128; ++offset) {
        for (uint8_t& b : memory) b = uint8_t(random.next() >> 56);
        std::memcpy(expected, memory, sizeof memory);
        const T v = T(random.next());
        T old;
        std::memcpy(&old, memory + offset, sizeof old);
        const T sum = T(old + v);
        std::memcpy(expected + offset, &sum, sizeof sum);
        const T seen = x64_unaligned_rmw<T>(c, memory + offset, [v](T was) { return T(was + v); });
        if (seen != old || std::memcmp(memory, expected, sizeof memory) != 0) ++wrong;
    }
    CHECK_EQ(wrong, 0);
}
TEST_CASE(unaligned) {
    any_address<uint8_t>();
    any_address<uint16_t>();
    any_address<uint32_t>();
    any_address<uint64_t>();
}

template <class T> static void compare_exchange() {
    constexpr uint64_t kAbove = sizeof(T) == 8 ? 0 : ~uint64_t(0) << (sizeof(T) % 8 * 8);          // the bits of a register that T leaves out
    const T there = T(0x8123456789ABCDEFull), other = T(there - 1), desired = T(0x1122334455667788ull);
    for (const unsigned offset : {0u, 1u, 5u, 13u}) {
        alignas(64) uint8_t memory[64] = {};
        const uint64_t m = address_of(memory + offset);
        X64Context c{};
        x64_store_plain<T>(m, there);
        c.r[X64_RAX] = (0x5A5A5A5A5A5A5A5Aull & kAbove) | there;
        const uint64_t rax = c.r[X64_RAX];
        x64_lock_cmpxchg<T>(c, m, desired, kAll);                               // equal: stored, and the accumulator keeps its upper half
        CHECK_EQ(x64_load_plain<T>(m), desired);
        CHECK_EQ(c.r[X64_RAX], rax);
        CHECK(c.zf && !c.cf && !c.sf && !c.of && c.pf && !c.af);

        x64_store_plain<T>(m, there);
        c.r[X64_RAX] = (0x5A5A5A5A5A5A5A5Aull & kAbove) | other;
        x64_lock_cmpxchg<T>(c, m, desired, kAll);                               // not equal: the accumulator receives it, as a register of that width is written
        CHECK_EQ(x64_load_plain<T>(m), there);
        CHECK_EQ(c.r[X64_RAX], sizeof(T) >= 4 ? uint64_t(there) : ((0x5A5A5A5A5A5A5A5Aull & kAbove) | there));
        CHECK(!c.zf && c.cf && c.sf && !c.of && c.pf && c.af);                  // other - there is -1
    }
    X64Context c{};
    c.r[X64_RAX] = there;
    CHECK(x64_cmpxchg_equal<T>(c, there, kAll) && c.zf);
    CHECK(!x64_cmpxchg_equal<T>(c, other, kAll) && !c.zf);
}
TEST_CASE(cmpxchg) {
    compare_exchange<uint8_t>();
    compare_exchange<uint16_t>();
    compare_exchange<uint32_t>();
    compare_exchange<uint64_t>();
}

TEST_CASE(cmpxchg_pairs) {
    for (const bool locked : {false, true}) {
        const auto eight = [&](X64Context& c, const void* p) { if (locked) x64_lock_cmpxchg8b(c, address_of(p), kAll); else x64_cmpxchg8b(c, address_of(p), kAll); };
        const auto sixteen = [&](X64Context& c, const void* p) { if (locked) x64_lock_cmpxchg16b(c, address_of(p), 0x77, kAll); else x64_cmpxchg16b(c, address_of(p), 0x77, kAll); };
        alignas(16) uint64_t m[3] = {0x1111111122222222ull, 0x3333333344444444ull, 0x55};
        X64Context c{};
        c.r[X64_RAX] = 0xAAAAAAAA22222222ull; c.r[X64_RDX] = 0xBBBBBBBB11111111ull;                 // the upper halves take no part
        c.r[X64_RBX] = 0xCCCCCCCC00000001ull; c.r[X64_RCX] = 0xDDDDDDDD00000002ull;
        c.cf = c.sf = c.pf = 1;
        eight(c, m);
        CHECK(c.zf && c.cf && c.sf && c.pf && !c.of && !c.af);
        CHECK(m[0] == 0x0000000200000001ull && m[1] == 0x3333333344444444ull);
        CHECK(c.r[X64_RAX] == 0xAAAAAAAA22222222ull && c.r[X64_RDX] == 0xBBBBBBBB11111111ull);
        eight(c, m);
        CHECK(!c.zf && c.cf && c.sf && c.pf && m[0] == 0x0000000200000001ull);
        CHECK(c.r[X64_RAX] == 1 && c.r[X64_RDX] == 2);

        m[0] = 0x1111111122222222ull;
        c.r[X64_RAX] = m[0]; c.r[X64_RDX] = m[1]; c.r[X64_RBX] = 7; c.r[X64_RCX] = 8;
        sixteen(c, m);
        CHECK(c.zf && c.cf && m[0] == 7 && m[1] == 8 && m[2] == 0x55);
        c.r[X64_RAX] = 7;                                                       // half of it is equal: not enough
        sixteen(c, m);
        CHECK(!c.zf && m[0] == 7 && m[1] == 8 && c.r[X64_RAX] == 7 && c.r[X64_RDX] == 8);
        bool stopped = false;
        try { sixteen(c, reinterpret_cast<const uint8_t*>(m) + 8); } catch (const Trap& t) { stopped = t.address == 0x77; }
        CHECK(stopped);
    }
}

// A bit string of 1024 bits, addressed from its middle.
template <class T> static void bit_offsets() {
    Random random;
    int wrong = 0;
    for (int offset = -500; offset < 500; ++offset)
        for (int kind = 0; kind < 3; ++kind) {
            alignas(64) uint8_t memory[128], expected[128];
            for (uint8_t& b : memory) b = uint8_t(random.next() >> 56);
            std::memcpy(expected, memory, sizeof memory);
            const int bit = 512 + offset;
            const uint8_t mask = uint8_t(1 << (bit & 7));
            const bool was = (expected[bit >> 3] & mask) != 0;
            if (kind == 0) expected[bit >> 3] |= mask;
            else if (kind == 1) expected[bit >> 3] &= uint8_t(~mask);
            else expected[bit >> 3] ^= mask;
            X64Context c{};
            c.zf = c.of = 1;
            c.cf = !was;
            const uint64_t m = x64_lock_bit_address<T>(address_of(memory + 64), T(offset));
            if (kind == 0) x64_lock_bts<T>(c, m, T(offset), kAll);
            else if (kind == 1) x64_lock_btr<T>(c, m, T(offset), kAll);
            else x64_lock_btc<T>(c, m, T(offset), kAll);
            if (c.cf != was || !c.zf || !c.of || std::memcmp(memory, expected, sizeof memory) != 0) ++wrong;
        }
    CHECK_EQ(wrong, 0);
}
TEST_CASE(bits) {
    bit_offsets<uint16_t>();
    bit_offsets<uint32_t>();
    bit_offsets<uint64_t>();
}

// ---------------------------------------------------------------------------------------------------- several threads
template <class T> static void count_together() {
    constexpr int kTimes = 20000;
    alignas(64) T counters[3] = {};
    std::atomic<uint64_t> tickets{0};
    on_threads(kThreads, [&](X64Context& c, int) {
        uint64_t sum = 0;
        for (int i = 0; i < kTimes; ++i) {
            x64_lock_inc<T>(c, address_of(&counters[0]), 0);
            x64_lock_sub<T>(c, address_of(&counters[1]), T(3), 0);
            sum += x64_lock_xadd<T>(c, address_of(&counters[2]), T(1), 0);
        }
        tickets.fetch_add(sum);
    });
    const uint64_t n = uint64_t(kThreads) * kTimes;
    CHECK_EQ(counters[0], T(n));
    CHECK_EQ(counters[1], T(0 - 3 * n));
    CHECK_EQ(counters[2], T(n));
    if (sizeof(T) >= 4) CHECK_EQ(tickets.load(), n * (n - 1) / 2);              // everybody had a different number
}
TEST_CASE(counting) {
    count_together<uint8_t>();
    count_together<uint16_t>();
    count_together<uint32_t>();
    count_together<uint64_t>();

    alignas(16) uint64_t pair[2] = {0, 0};                                      // two numbers that change together, by compare and exchange of 16 bytes
    uint64_t single = 0;
    on_threads(kThreads, [&](X64Context& c, int) {
        for (int i = 0; i < 3000; ++i) {
            c.r[X64_RAX] = c.r[X64_RDX] = 0;
            do {
                c.r[X64_RBX] = c.r[X64_RAX] + 1;
                c.r[X64_RCX] = c.r[X64_RDX] - 1;
                x64_lock_cmpxchg16b(c, address_of(pair), 0, kAll);
            } while (!c.zf);
            c.r[X64_RAX] = 0;
            do x64_lock_cmpxchg<uint64_t>(c, address_of(&single), c.r[X64_RAX] + 1, kAll); while (!c.zf);
        }
    });
    CHECK_EQ(pair[0], uint64_t(kThreads) * 3000);
    CHECK_EQ(pair[1], 0 - uint64_t(kThreads) * 3000);
    CHECK_EQ(single, uint64_t(kThreads) * 3000);
}

// lock xadd takes a number, plain loads wait for it, a plain store calls the next one: the data between is plain, and only the order of the console's processor protects it.
TEST_CASE(ticket_lock) {
    struct { alignas(64) uint32_t next = 0; alignas(64) uint32_t serving = 0; alignas(64) uint64_t a = 0; alignas(64) uint64_t b = 0; } lock;
    std::atomic<int> torn{0};
    on_threads(kThreads, [&](X64Context& c, int) {
        for (int i = 0; i < 500; ++i) {
            const uint32_t mine = x64_lock_xadd<uint32_t>(c, address_of(&lock.next), 1, 0);
            while (load(address_of(&lock.serving)) != mine) std::this_thread::yield();
            const uint64_t a = x64_load_plain<uint64_t>(address_of(&lock.a)), b = x64_load_plain<uint64_t>(address_of(&lock.b));
            if (a != b) torn.fetch_add(1);
            x64_store_plain<uint64_t>(address_of(&lock.a), a + 1);
            x64_store_plain<uint64_t>(address_of(&lock.b), b + 1);
            store(address_of(&lock.serving), mine + 1);
        }
    });
    CHECK_EQ(torn.load(), 0);
    CHECK_EQ(lock.a, uint64_t(kThreads) * 500);
    CHECK_EQ(lock.b, uint64_t(kThreads) * 500);
}

// Counters at addresses that are not aligned: inside 8 bytes, across 8, across 16, across two lines. Half of the threads use the instruction, or on x86, where a locked
// instruction across lines is what systems punish, what stands in for it elsewhere. The other half count in the bytes on both sides, which nobody may lose.
TEST_CASE(unaligned_counters) {
    for (const unsigned offset : {1u, 6u, 13u, 62u}) {
        alignas(64) uint8_t memory[128] = {};
        const bool instruction = X64_ATOMICS_NEED_ALIGNMENT || offset + 4 <= 64;
        on_threads(kThreads, [&](X64Context& c, int number) {
            for (int i = 0; i < 4000; ++i) {
                if (number & 1) x64_lock_inc<uint8_t>(c, address_of(memory + (number & 2 ? offset - 1 : offset + 4)), 0);
                else if (instruction) x64_lock_add<uint32_t>(c, address_of(memory + offset), 1, 0);
                else x64_unaligned_rmw<uint32_t>(c, memory + offset, [](uint32_t old) { return old + 1; });
            }
        });
        CHECK_EQ(x64_load_plain<uint32_t>(address_of(memory + offset)), uint32_t(kThreads / 2 * 4000));
        CHECK_EQ(memory[offset - 1], uint8_t(kThreads / 4 * 4000));
        CHECK_EQ(memory[offset + 4], uint8_t(kThreads / 4 * 4000));
    }
}

struct alignas(64) Line { uint32_t v[16]; };
static constexpr int kLines = 2048;

// Two threads that each raise a flag and then look at the other's: with a locked instruction in between, one of them must see the other. Without a full fence both can miss.
TEST_CASE(lock_is_a_fence) {
    std::vector<Line> x(kLines), y(kLines);
    int both_missed = 0;
    for (int round = 0; round < 40; ++round) {
        std::memset(static_cast<void*>(x.data()), 0, kLines * sizeof(Line));
        std::memset(static_cast<void*>(y.data()), 0, kLines * sizeof(Line));
        std::vector<uint32_t> saw[2] = {std::vector<uint32_t>(kLines), std::vector<uint32_t>(kLines)};
        on_threads(2, [&](X64Context& c, int number) {
            alignas(8) uint32_t own = 0;
            std::vector<Line>&mine = number ? y : x, &others = number ? x : y;
            for (int i = 0; i < kLines; ++i) {
                store(address_of(&mine[size_t(i)].v[0]), 1);
                if (round & 1) { c.r[X64_RAX] = 1; x64_lock_cmpxchg<uint32_t>(c, address_of(&own), 2, 0); }      // it fails: a fence all the same
                else x64_lock_or<uint32_t>(c, address_of(&own), 0, 0);
                saw[number][size_t(i)] = load(address_of(&others[size_t(i)].v[0]));
            }
        });
        for (int i = 0; i < kLines; ++i) both_missed += !saw[0][size_t(i)] && !saw[1][size_t(i)];
    }
    CHECK_EQ(both_missed, 0);
}

// A repeated store between two flags: whoever sees the second flag sees the bytes, and whoever sees the last byte sees the first flag.
TEST_CASE(order_around_strings) {
    std::vector<Line> before(kLines), data(kLines), after(kLines);
    Line ones;
    std::memset(&ones, 0x11, sizeof ones);
    int early = 0, late = 0;
    for (int round = 0; round < 40; ++round) {
        for (std::vector<Line>* v : {&before, &data, &after}) std::memset(static_cast<void*>(v->data()), 0, kLines * sizeof(Line));
        on_threads(2, [&](X64Context& c, int number) {
            for (size_t i = 0; i < size_t(kLines); ++i) {
                const uint64_t first = address_of(&before[i].v[0]), bytes = address_of(&data[i]), second = address_of(&after[i].v[0]);
                if (number == 0) {
                    store(first, 1);
                    c.r[X64_RDI] = bytes;
                    if (round & 1) { c.r[X64_RCX] = 64; c.r[X64_RSI] = address_of(&ones); x64_rep_movs<uint8_t, uint64_t>(c, 0, true); }
                    else { c.r[X64_RCX] = 16; c.r[X64_RAX] = 0x11111111; x64_rep_stos<uint32_t, uint64_t>(c, true); }
                    store(second, 1);
                    continue;
                }
                if (load(bytes + 60) != 0 && load(first) == 0) ++early;
                for (int spins = 0; spins < 200; ++spins)
                    if (load(second) != 0) { late += std::memcmp(X64_MEM(bytes), &ones, sizeof ones) != 0; break; }
            }
        });
    }
    CHECK_EQ(early, 0);
    CHECK_EQ(late, 0);
}

// ---------------------------------------------------------------------------------------------------- strings
// What the processor does, said in the slowest way.
template <class T> static void one_by_one(uint8_t* to, const uint8_t* from, size_t count, bool down) {
    for (size_t i = 0; i < count; ++i) {
        T v;
        std::memcpy(&v, from, sizeof v);
        std::memcpy(to, &v, sizeof v);
        if (down) { to -= sizeof(T); from -= sizeof(T); } else { to += sizeof(T); from += sizeof(T); }
    }
}
template <class T> static void copies_of() {
    static uint8_t memory[1200], expected[1200];
    Random random;
    int wrong = 0;
    for (int down = 0; down < 2; ++down)
        for (int distance = -70; distance <= 70; ++distance)
            for (size_t count = 0; count <= 40; ++count) {
                for (size_t i = 0; i < sizeof memory; i += 8) { const uint64_t q = random.next(); std::memcpy(memory + i, &q, 8); }
                std::memcpy(expected, memory, sizeof memory);
                one_by_one<T>(expected + 600 + distance, expected + 600, count, down != 0);
                X64Context c{};
                c.df = uint8_t(down);
                c.r[X64_RCX] = count;
                c.r[X64_RSI] = address_of(memory + 600) - 0x1000;               // the rest of the address comes from the segment
                c.r[X64_RDI] = address_of(memory + 600 + distance);
                const uint64_t moved = down ? 0 - uint64_t(count * sizeof(T)) : uint64_t(count * sizeof(T)), rsi = c.r[X64_RSI] + moved, rdi = c.r[X64_RDI] + moved;
                x64_rep_movs<T, uint64_t>(c, 0x1000, true);
                if (std::memcmp(memory, expected, sizeof memory) != 0 || c.r[X64_RSI] != rsi || c.r[X64_RDI] != rdi || c.r[X64_RCX] != 0) ++wrong;
            }
    CHECK_EQ(wrong, 0);
}
TEST_CASE(copies) {
    copies_of<uint8_t>();
    copies_of<uint16_t>();
    copies_of<uint32_t>();
    copies_of<uint64_t>();
}

TEST_CASE(long_copies) {                               // 1 MB, a few bytes apart, both ways
    constexpr size_t kBytes = 1 << 20;
    std::vector<uint8_t> memory(kBytes + 64), expected;
    Random random;
    for (const size_t distance : {size_t(1), size_t(3), size_t(16), size_t(17)})
        for (int kind = 0; kind < 4; ++kind) {
            const bool down = (kind & 1) != 0, ahead = (kind & 2) == 0;
            for (uint8_t& b : memory) b = uint8_t(random.next() >> 56);
            expected = memory;
            const size_t from = (ahead ? 0 : distance) + (down ? kBytes - 1 : 0), to = (ahead ? distance : 0) + (down ? kBytes - 1 : 0);
            one_by_one<uint8_t>(expected.data() + to, expected.data() + from, kBytes, down);
            X64Context c{};
            c.df = down;
            c.r[X64_RCX] = kBytes;
            c.r[X64_RSI] = address_of(memory.data() + from);
            c.r[X64_RDI] = address_of(memory.data() + to);
            x64_rep_movs<uint8_t, uint64_t>(c, 0, true);
            CHECK(memory == expected);
        }
}

template <class T> static void fills_of() {
    static uint8_t memory[400], expected[400];
    int wrong = 0;
    for (int down = 0; down < 2; ++down)
        for (const T v : {T(0), T(0x4242424242424242ull), T(0x0123456789ABCDEFull)})
            for (size_t count = 0; count <= 20; ++count) {
                std::memset(memory, 0x99, sizeof memory);
                std::memset(expected, 0x99, sizeof expected);
                for (size_t i = 0; i < count; ++i) std::memcpy(down ? expected + 201 - i * sizeof(T) : expected + 201 + i * sizeof(T), &v, sizeof v);
                X64Context c{};
                c.df = uint8_t(down);
                c.r[X64_RCX] = count;
                c.r[X64_RAX] = v;
                c.r[X64_RDI] = address_of(memory + 201);
                const uint64_t rdi = down ? c.r[X64_RDI] - count * sizeof(T) : c.r[X64_RDI] + count * sizeof(T);
                x64_rep_stos<T, uint64_t>(c, true);
                if (std::memcmp(memory, expected, sizeof memory) != 0 || c.r[X64_RDI] != rdi || c.r[X64_RCX] != 0) ++wrong;
            }
    CHECK_EQ(wrong, 0);
}
TEST_CASE(fills) {
    fills_of<uint8_t>();
    fills_of<uint16_t>();
    fills_of<uint32_t>();
    fills_of<uint64_t>();
}

// The prefix 67: esi, edi and ecx. What is above them in the registers takes no part, and goes when they are written.
TEST_CASE(short_addresses) {
    uint32_t lowest = 0;
    CHECK((x64_string_range<uint8_t, uint32_t>(0xFFFFFFF0u, 0x10, false, lowest)) && lowest == 0xFFFFFFF0u);
    CHECK(!(x64_string_range<uint8_t, uint32_t>(0xFFFFFFF0u, 0x11, false, lowest)));                   // the last byte would be at 0
    CHECK(!(x64_string_range<uint64_t, uint32_t>(0x1000, 0x20000001u, false, lowest)));                 // more than 4 GiB of elements
    CHECK((x64_string_range<uint32_t, uint32_t>(8, 3, true, lowest)) && lowest == 0);
    CHECK(!(x64_string_range<uint32_t, uint32_t>(8, 4, true, lowest)));

#if defined(__APPLE__)
    std::printf("    no memory below 4 GiB on this system: the instructions themselves are not run\n");
#else
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = 64 << 10;
    desc.flags = NUE_VM_RESERVE_EXACT;
    nue_vm_region region = 0;
    void* base = nullptr;
    for (uint64_t at = 0x10000000; at < 0xF0000000 && !region; at += 0x10000000) {
        desc.preferred = reinterpret_cast<const void*>(static_cast<uintptr_t>(at));
        if (nue_vm_reserve(&desc, &region, &base) != NUE_OK) region = 0;
    }
    CHECK(region != 0);
    if (!region) return;
    CHECK_EQ(nue_vm_commit(region, 0, 64 << 10, NUE_VM_READ | NUE_VM_WRITE), NUE_OK);
    char* const text = static_cast<char*>(base);
    const uint64_t low = address_of(base), above = 0xDEADBEEF00000000ull;
    const auto fresh = [&](uint64_t count) {
        std::memcpy(text, "abcdefgh", 8);
        std::memcpy(text + 16, "abcdXfgh", 8);
        X64Context c{};
        c.r[X64_RSI] = above | low;
        c.r[X64_RDI] = above | (low + 16);
        c.r[X64_RCX] = above | count;
        c.r[X64_RAX] = 'X';
        return c;
    };

    X64Context c = fresh(0);
    x64_rep_movs<uint8_t, uint32_t>(c, 0, true);                                // a count of 0 in ecx: nothing at all changes
    CHECK(c.r[X64_RSI] == (above | low) && c.r[X64_RDI] == (above | (low + 16)) && c.r[X64_RCX] == above);

    c = fresh(8);
    x64_rep_movs<uint8_t, uint32_t>(c, 0, true);
    CHECK(std::memcmp(text + 16, "abcdefgh", 8) == 0 && c.r[X64_RSI] == low + 8 && c.r[X64_RDI] == low + 24 && c.r[X64_RCX] == 0);

    c = fresh(3);
    c.df = 1;
    x64_rep_stos<uint8_t, uint32_t>(c, true);
    CHECK(std::memcmp(text + 14, "XXX", 3) == 0 && text[13] != 'X' && c.r[X64_RDI] == low + 13);

    c = fresh(8);
    x64_rep_cmps<uint8_t, uint32_t, true>(c, 0, kAll);                          // the fifth letter differs: 'e' - 'X' is 13
    CHECK(!c.zf && !c.cf && !c.sf && c.r[X64_RCX] == 3 && c.r[X64_RSI] == low + 5 && c.r[X64_RDI] == low + 21);

    c = fresh(8);
    x64_rep_scas<uint8_t, uint32_t, false>(c, kAll);
    CHECK(c.zf && c.r[X64_RCX] == 3 && c.r[X64_RDI] == low + 21);

    c = fresh(2);
    x64_rep_lods<uint32_t, uint32_t>(c, 0);
    CHECK(c.r[X64_RAX] == 0x68676665 && c.r[X64_RSI] == low + 8 && c.r[X64_RCX] == 0);

    c = fresh(9);
    x64_movs<uint16_t, uint32_t>(c, 0);
    CHECK(c.r[X64_RSI] == low + 2 && c.r[X64_RDI] == low + 18 && c.r[X64_RCX] == (above | 9));       // no repeat: the count is not looked at
    x64_stos<uint16_t, uint32_t>(c);
    CHECK(text[18] == 'X' && text[19] == 0 && c.r[X64_RDI] == low + 20);
    c.df = 1;
    x64_lods<uint8_t, uint32_t>(c, 0);
    CHECK(c.r[X64_RAX] == 'c' && c.r[X64_RSI] == low + 1);
    x64_cmps<uint8_t, uint32_t>(c, 0, kAll);                                    // 'b' with the X at 20
    CHECK(!c.zf && c.r[X64_RSI] == low && c.r[X64_RDI] == low + 19);
    x64_scas<uint8_t, uint32_t>(c, kAll);                                       // 'c' with the 0 at 19
    CHECK(!c.zf && !c.cf && c.r[X64_RDI] == low + 18);
    CHECK_EQ(nue_vm_release(region), NUE_OK);
#endif
}

TEST_MAIN_BEGIN
    RUN(arithmetic);
    RUN(unaligned);
    RUN(cmpxchg);
    RUN(cmpxchg_pairs);
    RUN(bits);
    RUN(counting);
    RUN(ticket_lock);
    RUN(unaligned_counters);
    RUN(lock_is_a_fence);
    RUN(order_around_strings);
    RUN(copies);
    RUN(long_copies);
    RUN(fills);
    RUN(short_addresses);
TEST_MAIN_END
