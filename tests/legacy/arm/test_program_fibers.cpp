// Fibers: a hundred that pass on to each other a thousand times each, registers and rounding modes that stay with their fiber, exceptions of C++ inside them and across
// switches, the page below a stack, and fibers that go from one thread of the host to another. The same file is built with the address and the thread sanitizer as well
// (a32/interrupt/guest.cmake).
#include "nue_legacy/arm/fiber.hpp"
#include "nue_test.h"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#if defined(__x86_64__)
#include <immintrin.h>
#endif
#if !defined(_WIN32)
#include <unistd.h>
#endif

using namespace nue::legacy::arm;

namespace {
// The rounding mode: 0 to the nearest, 1 down, 2 up, 3 towards zero, in the order of x86.
#if defined(__x86_64__)
uint32_t rounding() { return _mm_getcsr() >> 13 & 3; }
void set_rounding(uint32_t v) { _mm_setcsr((_mm_getcsr() & ~0x6000u) | v << 13); }
#else
uint64_t control() { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
uint32_t swapped(uint32_t v) { return v == 1 ? 2 : v == 2 ? 1 : v; }                     // up is 1 there
uint32_t rounding() { return swapped(uint32_t(control() >> 22 & 3)); }
void set_rounding(uint32_t v) { const uint64_t to = (control() & ~(uint64_t(3) << 22)) | uint64_t(swapped(v)) << 22; __asm__ volatile("msr fpcr, %0" : : "r"(to)); }
#endif

Fiber* g_main;
constexpr int kFibers = 100, kRounds = 1000;

// ---- a ring
struct Member { Fiber* fiber = nullptr; int index = 0, rounds = 0; uint64_t sum = 0; bool good = true; };
Member g_ring[kFibers];

// Values that the compiler keeps in registers over the switch, whole numbers and floats.
void member(void* p) {
    Member& me = *static_cast<Member*>(p);
    uint64_t a = uint64_t(me.index) + 1, b = a * 3, c = a * 5, d = a * 7;
    double x = me.index + 0.5, y = x * 2, z = x * 3;
    set_rounding(uint32_t(me.index & 3));
    for (;;) {
        ++me.rounds;
        a += b; b ^= c; c += d; d = d << 1 | d >> 63;
        x += 1; y += x; z -= x;
        me.good = me.good && rounding() == uint32_t(me.index & 3);
        const bool last = me.index == kFibers - 1;
        fiber_switch(me.fiber, last ? g_main : g_ring[me.index + 1].fiber);
        me.sum = a + b + c + d + uint64_t(x) + uint64_t(int64_t(y)) + uint64_t(int64_t(z));
    }
}
uint64_t alone(int index, int rounds) {                                     // what the sum of a member is after that many rounds
    uint64_t a = uint64_t(index) + 1, b = a * 3, c = a * 5, d = a * 7;
    double x = index + 0.5, y = x * 2, z = x * 3;
    for (int n = 0; n < rounds; ++n) { a += b; b ^= c; c += d; d = d << 1 | d >> 63; x += 1; y += x; z -= x; }
    return a + b + c + d + uint64_t(x) + uint64_t(int64_t(y)) + uint64_t(int64_t(z));
}
}  // namespace

TEST_CASE(ring) {
    g_main = fiber_from_thread();
    CHECK(g_main != nullptr);
    fiber_switch(g_main, g_main);
    for (int n = 0; n < kFibers; ++n) {
        g_ring[n].index = n;
        g_ring[n].fiber = fiber_create(64 << 10, &member, &g_ring[n]);
        CHECK(g_ring[n].fiber != nullptr);
    }
    const auto start = std::chrono::steady_clock::now();
    for (int n = 0; n < kRounds; ++n) fiber_switch(g_main, g_ring[0].fiber);
    const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
    std::printf("  %.0f ns for a switch\n", ns / (kRounds * (kFibers + 1)));
    CHECK_EQ(rounding(), 0u);
    for (int n = 0; n < kFibers; ++n) {
        CHECK(g_ring[n].good && g_ring[n].rounds == kRounds);
        CHECK_EQ(g_ring[n].sum, alone(n, kRounds - 1));                     // the last switch did not come back
        fiber_destroy(g_ring[n].fiber);
    }
    fiber_end_thread(g_main);
}

// A fiber starts in the mode of whoever creates it, whatever mode the one has that switches to it first.
TEST_CASE(mode_at_the_start) {
    static Fiber* s_fiber;
    static uint32_t s_mode;
    g_main = fiber_from_thread();
    set_rounding(3);
    s_fiber = fiber_create(64 << 10, [](void*) { for (;;) { s_mode = rounding(); set_rounding(1); fiber_switch(s_fiber, g_main); } }, nullptr);
    set_rounding(2);
    fiber_switch(g_main, s_fiber);
    CHECK_EQ(s_mode, 3u);
    CHECK_EQ(rounding(), 2u);
    fiber_switch(g_main, s_fiber);
    CHECK_EQ(s_mode, 1u);
    set_rounding(0);
    fiber_destroy(s_fiber);
    fiber_end_thread(g_main);
}

// ---- exceptions. Each fiber throws, is switched away while it handles that, throws once more inside, and finds its own again afterwards.
namespace {
struct Thrower { Fiber* fiber = nullptr; int index = 0, caught = 0, destroyed = 0; std::string wrong; };
Thrower g_throwers[4];
struct Counts { int& n; ~Counts() { ++n; } };
void next_thrower(int index) { fiber_switch(g_throwers[index].fiber, index + 1 < int(std::size(g_throwers)) ? g_throwers[index + 1].fiber : g_main); }
__attribute__((noinline)) void throws(Thrower& me, const std::string& what, int deep) {
    const Counts counts{me.destroyed};
    if (deep) throws(me, what, deep - 1);
    else throw std::runtime_error(what);
}
void thrower(void* p) {
    Thrower& me = *static_cast<Thrower*>(p);
    const auto expect = [&](const std::string& is, const std::string& wanted) { if (is != wanted) me.wrong += "[" + is + " instead of " + wanted + "]"; };
    for (int round = 0;; ++round) {
        const std::string mine = std::to_string(me.index) + " " + std::to_string(round);
        try {
            throws(me, mine, 5);
        } catch (const std::exception& e) {
            next_thrower(me.index);                                         // the others throw meanwhile
            expect(e.what(), mine);
            try {
                try { throws(me, "inner " + mine, 2); } catch (...) { next_thrower(me.index); throw; }
            } catch (const std::exception& inner) { expect(inner.what(), "inner " + mine); }
            try { std::rethrow_exception(std::current_exception()); } catch (const std::exception& again) { expect(again.what(), mine); }
            ++me.caught;
        }
        if (std::current_exception() || std::uncaught_exceptions()) me.wrong += "[something is left]";
        next_thrower(me.index);
    }
}
}  // namespace
TEST_CASE(exceptions) {
    g_main = fiber_from_thread();
    for (int n = 0; n < int(std::size(g_throwers)); ++n) {
        g_throwers[n].index = n;
        g_throwers[n].fiber = fiber_create(256 << 10, &thrower, &g_throwers[n]);
        CHECK(g_throwers[n].fiber != nullptr);
    }
    constexpr int kTimes = 200;
    for (int n = 0; n < 3 * kTimes; ++n) {
        try { throw std::runtime_error("main"); } catch (const std::exception& e) {
            fiber_switch(g_main, g_throwers[0].fiber);
            CHECK_STR(e.what(), "main");
        }
        CHECK(!std::current_exception());
    }
    for (Thrower& t : g_throwers) {
        CHECK_EQ(t.caught, kTimes);
        CHECK_EQ(t.destroyed, kTimes * (6 + 3));
        CHECK_STR(t.wrong.c_str(), "");
        fiber_destroy(t.fiber);
    }
    fiber_end_thread(g_main);
}

// ---- a fiber that goes from thread to thread of the host: one at a time, as a bridge with a baton does it
TEST_CASE(other_threads) {
    static Fiber *s_fiber, *s_back;
    static uint64_t s_sum;
    s_sum = 0;
    s_fiber = fiber_create(128 << 10, [](void*) {
        for (uint64_t n = 1;; ++n) {
            try { throw n; } catch (uint64_t v) { s_sum += v; }
            fiber_switch(s_fiber, s_back);
        }
    }, nullptr);
    CHECK(s_fiber != nullptr);
    for (int n = 0; n < 20; ++n) {
        std::thread([] {
            Fiber* const me = fiber_from_thread();
            for (int k = 0; k < 5; ++k) { s_back = me; fiber_switch(me, s_fiber); }
            fiber_end_thread(me);
        }).join();
    }
    CHECK_EQ(s_sum, 5050u);
    fiber_destroy(s_fiber);
}

// ---- the page below a stack cannot be written. The kernel is asked, so that nobody has to catch a signal
#if !defined(_WIN32)
namespace { uintptr_t g_inside; int g_deep_sum; }
__attribute__((noinline)) static int deep(int n) {
    volatile char room[1024];
    room[size_t(n) % sizeof room] = char(n);
    return n ? deep(n - 1) + room[size_t(n) % sizeof room] * 0 + 1 : 0;
}
TEST_CASE(guard_page) {
    static Fiber* s_fiber;
    const auto page = uintptr_t(sysconf(_SC_PAGESIZE));
    const size_t bytes = 16 * page;
    g_main = fiber_from_thread();
    s_fiber = fiber_create(bytes - 100, [](void*) {                         // rounded up
        g_inside = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
        g_deep_sum = deep(20);
        fiber_switch(s_fiber, g_main);
    }, nullptr);
    fiber_switch(g_main, s_fiber);
    CHECK_EQ(g_deep_sum, 20);
    const uintptr_t top = (g_inside + page) & ~(page - 1), low = top - bytes;
    int ends[2];
    CHECK(pipe(ends) == 0);
    CHECK_EQ(write(ends[1], reinterpret_cast<const void*>(low), 1), 1);     // the last byte of the stack is there
    errno = 0;
    CHECK(write(ends[1], reinterpret_cast<const void*>(low - 1), 1) == -1 && errno == EFAULT);
    CHECK(write(ends[1], reinterpret_cast<const void*>(low - page), 1) == -1);
    close(ends[0]);
    close(ends[1]);
    fiber_destroy(s_fiber);
    fiber_end_thread(g_main);
}
#endif

TEST_CASE(many_come_and_go) {
    static Fiber* s_fiber;
    static int s_ran;
    s_ran = 0;
    g_main = fiber_from_thread();
    for (int n = 0; n < 2000; ++n) {
        s_fiber = fiber_create(1 << 20, [](void* p) { s_ran += int(reinterpret_cast<intptr_t>(p)); fiber_switch(s_fiber, g_main); }, reinterpret_cast<void*>(intptr_t(1)));
        if (!s_fiber) { CHECK(false); break; }
        fiber_switch(g_main, s_fiber);
        fiber_destroy(s_fiber);
    }
    CHECK_EQ(s_ran, 2000);
    fiber_end_thread(g_main);
}

TEST_MAIN_BEGIN
RUN(ring);
RUN(mode_at_the_start);
RUN(exceptions);
RUN(other_threads);
#if !defined(_WIN32)
RUN(guard_page);
#endif
RUN(many_come_and_go);
TEST_MAIN_END
