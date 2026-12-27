// Exclusive loads and stores of the ARMv6 (nue_legacy/arm/a32/media.h) by themselves: what makes a store fail, in all four sizes and both kinds of memory, and two threads of
// the host that count in one place without losing a step.
#include "nue_legacy/arm/a32/media.h"
#include "nue_test.h"

#include <atomic>
#include <thread>
#include <vector>

using namespace nue::legacy::arm;

namespace {

constexpr uint32_t kAt = 0x02000040;                                            // the paged model needs a real address; the flat one gets a base that fits
struct Memory {
    alignas(16) uint8_t bytes[kA32PageBytes] = {};
    std::vector<uint8_t*> pages = std::vector<uint8_t*>(kA32Pages);
    A32Core core;
    A32Context& c = core.c;
    uint8_t* base;
    Memory() {
        pages[kAt >> kA32PageShift] = bytes;
        c.read_pages = c.write_pages = pages.data();
        base = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(bytes) - (kAt & ~(kA32PageBytes - 1)));
        for (uint32_t i = 0; i < 64; ++i) place()[i] = uint8_t(0x10 + i);
    }
    uint8_t* place() { return bytes + (kAt & (kA32PageBytes - 1)); }
    template <class T> T at(uint32_t offset = 0) { T v; std::memcpy(&v, place() + offset, sizeof v); return v; }
    template <class T> void put(T v, uint32_t offset = 0) { std::memcpy(place() + offset, &v, sizeof v); }
};

template <A32Memory model, class T> void one_size() {
    Memory m;
    A32Context& c = m.c;
    const auto load = [&](uint32_t offset = 0) { return a32_ldrex<model, T>(c, m.base, kAt + offset); };
    const auto store = [&](T v, uint32_t offset = 0) { return a32_strex<model, T>(c, m.base, kAt + offset, v); };
    const T first = m.at<T>();
    const T after = m.at<T>(sizeof(T));

    CHECK_EQ(store(T(1)), 1u);                                                  // nothing was loaded
    CHECK_EQ(m.at<T>(), first);
    CHECK_EQ(load(), first);
    CHECK_EQ(store(T(first + 1)), 0u);
    CHECK_EQ(m.at<T>(), T(first + 1));
    CHECK_EQ(m.at<T>(sizeof(T)), after);                                        // and nothing beside it
    CHECK_EQ(store(T(7)), 1u);                                                  // the first store used the load up
    CHECK_EQ(m.at<T>(), T(first + 1));

    load();
    c.exclusive_bytes = 0;                                                      // clrex
    CHECK_EQ(store(T(7)), 1u);
    load();
    CHECK_EQ(store(T(7), sizeof(T)), 1u);                                       // another place, and now the load is used up as well
    CHECK_EQ(store(T(7)), 1u);
    load();
    CHECK_EQ(load(sizeof(T)), after);                                           // the last load counts
    CHECK_EQ(store(T(7)), 1u);
    CHECK_EQ(m.at<T>(), T(first + 1));
    CHECK_EQ(m.at<T>(sizeof(T)), after);

    load();
    CHECK_EQ((a32_strex<model, uint8_t>(c, m.base, kAt, 9)), sizeof(T) == 1 ? 0u : 1u);        // another size
    m.put(first);
}
// Only a memory that several threads share has to notice: the paged one belongs to one processor.
template <class T> void somebody_else() {
    Memory m;
    const T first = a32_ldrex<A32Memory::Flat, T>(m.c, m.base, kAt);
    m.put(T(first ^ (T(1) << (sizeof(T) * 8 - 1))));                            // the uppermost bit: all of the value is compared
    const T changed = m.at<T>();
    CHECK_EQ((a32_strex<A32Memory::Flat, T>(m.c, m.base, kAt, T(5))), 1u);
    CHECK_EQ(m.at<T>(), changed);
    // Where NUE differs from the console: the same value again is no change.
    a32_ldrex<A32Memory::Flat, T>(m.c, m.base, kAt);
    m.put(T(0));
    m.put(changed);
    CHECK_EQ((a32_strex<A32Memory::Flat, T>(m.c, m.base, kAt, T(5))), 0u);
    CHECK_EQ(m.at<T>(), T(5));
}

constexpr uint32_t kTimes = 1000000;
template <class F> void two_threads(F&& body) {
    std::atomic<int> here{0};
    const auto run = [&](uint32_t me) {
        for (++here; here < 2;) {}                                              // both begin at the same moment
        body(me);
    };
    std::thread other([&] { run(1); });
    run(0);
    other.join();
}
template <class T> void counting() {
    Memory m;
    m.put(T(0));
    m.put(uint64_t(0x1122334455667788), 8);
    A32Core second;
    uint32_t refused[2] = {};
    two_threads([&](uint32_t me) {
        A32Context& c = me ? second.c : m.c;
        uint32_t times = 0;
        for (uint32_t i = 0; i < kTimes; ++i)
            while (a32_strex<A32Memory::Flat, T>(c, m.base, kAt, T(a32_ldrex<A32Memory::Flat, T>(c, m.base, kAt) + 1))) ++times;
        refused[me] = times;
    });
    CHECK_EQ(m.at<T>(), T(2 * uint64_t(kTimes)));
    CHECK_EQ(m.at<uint64_t>(8), uint64_t(0x1122334455667788));
    std::printf("  %zu bytes: %u and %u stores refused\n", sizeof(T), refused[0], refused[1]);
}

}  // namespace

TEST_CASE(what_makes_a_store_fail) {
    one_size<A32Memory::Flat, uint8_t>();
    one_size<A32Memory::Flat, uint16_t>();
    one_size<A32Memory::Flat, uint32_t>();
    one_size<A32Memory::Flat, uint64_t>();
    one_size<A32Memory::Pages, uint8_t>();
    one_size<A32Memory::Pages, uint16_t>();
    one_size<A32Memory::Pages, uint32_t>();
    one_size<A32Memory::Pages, uint64_t>();
    somebody_else<uint8_t>();
    somebody_else<uint16_t>();
    somebody_else<uint32_t>();
    somebody_else<uint64_t>();
}
TEST_CASE(two_threads_count) {
    counting<uint8_t>();
    counting<uint16_t>();
    counting<uint32_t>();
    counting<uint64_t>();
}
// A lock that swp takes, as code from before the ARMv6 does; the counter that it guards is an ordinary word. The barriers are what a game writes there: to coprocessor 15.
TEST_CASE(a_lock_with_swp) {
    Memory m;
    m.put(uint32_t(0));
    m.put(uint32_t(0), 4);
    A32Core second;
    constexpr uint32_t kRounds = 100000;
    two_threads([&](uint32_t me) {
        A32Context& c = me ? second.c : m.c;
        for (uint32_t i = 0; i < kRounds; ++i) {
            while (a32_swp<A32Memory::Flat, 6>(c, m.base, kAt, 1)) std::this_thread::yield();
            a32_barrier(15, 0, 7, 10, 5);
            a32_str<A32Memory::Flat, 6>(c, m.base, kAt + 4, a32_ldr<A32Memory::Flat, 6>(c, m.base, kAt + 4) + 1);
            a32_barrier(15, 0, 7, 10, 5);
            a32_str<A32Memory::Flat, 6>(c, m.base, kAt, 0);
        }
    });
    CHECK_EQ(m.at<uint32_t>(4), 2 * kRounds);
}
TEST_CASE(which_writes_are_barriers) {
    CHECK(a32_barrier(15, 0, 7, 10, 4) && a32_barrier(15, 0, 7, 10, 5) && a32_barrier(15, 0, 7, 5, 4));
    CHECK(!a32_barrier(15, 0, 7, 5, 0) && !a32_barrier(15, 0, 7, 10, 1) && !a32_barrier(15, 0, 7, 0, 4));        // caches, and waiting for an interrupt: not for user mode
    CHECK(!a32_barrier(14, 0, 7, 10, 5) && !a32_barrier(15, 1, 7, 10, 5) && !a32_barrier(15, 0, 13, 0, 3));
}

TEST_MAIN_BEGIN
RUN(what_makes_a_store_fail);
RUN(two_threads_count);
RUN(a_lock_with_swp);
RUN(which_writes_are_barriers);
TEST_MAIN_END
