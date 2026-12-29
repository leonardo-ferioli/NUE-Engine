// What the title's threads wait on: mutexes of every type, condition variables, reader-writer locks, barriers and spin locks, each under eight threads; their rules and errors, one
// thread at a time; timeouts; static initialisers that eight threads use first at the same moment; and the wake-ups that must not be lost when some waiters give up and others
// are interrupted. Functions are called as a title calls them: by NID, through the tables. Everything runs a hundred times in one process.
#include "nue_test.h"
#include "support/guest.hpp"

#include "nue_legacy/ps4/system/system.hpp"
#include "threads/pthread.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace nue::legacy::ps4;
namespace sys = nue::legacy::ps4::system;

// The harness counts without a lock; threads check with this.
static std::mutex g_checking;
#define EXPECT(cond) do { const bool good_ = (cond); std::lock_guard checking_(g_checking); ++nue_test::checks(); \
    if (!good_) { ++nue_test::failures(); std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define EXPECT_EQ(a, b) do { const auto va_ = (a); const auto vb_ = (b); std::lock_guard checking_(g_checking); ++nue_test::checks(); \
    if (!(va_ == vb_)) { ++nue_test::failures(); std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, (long long)va_, (long long)vb_); } } while (0)

template <size_t N> struct Text { char text[N]; constexpr Text(const char (&t)[N]) { for (size_t i = 0; i < N; ++i) text[i] = t[i]; } };
template <size_t N> Text(const char (&)[N]) -> Text<N>;
template <Text Name, class R = int32_t, class... A> static R sce(A... a) {
    static const uint64_t f = guest::address_of("libkernel", Name.text);
    return call_guest<R>(current(), f, a...);
}
template <Text Name, class R = int32_t, class... A> static R posix(A... a) {
    static const uint64_t f = guest::address_of("libScePosix", Name.text);
    return call_guest<R>(current(), f, a...);
}

static constexpr uint64_t kNull = 0;
static constexpr int kThreads = 8;
static constexpr int32_t kNotOwner = kernel_error(kEPERM), kBad = kernel_error(kEINVAL), kBusy = kernel_error(kEBUSY), kDead = kernel_error(kEDEADLK), kLate = kernel_error(kETIMEDOUT);
struct Timespec { int64_t s, ns; };

static uint64_t now_us() { return sce<"sceKernelGetProcessTime", uint64_t>(); }
static Timespec moment(int32_t clock, int64_t microseconds) {                          // from now, by that clock
    Timespec t{};
    EXPECT_EQ(sce<"sceKernelClockGettime">(clock, &t), 0);
    const int64_t ns = t.ns + microseconds * 1000;
    return {t.s + ns / 1'000'000'000, ns % 1'000'000'000};
}
static bool reached(int32_t clock, const Timespec& m) {
    const Timespec t = moment(clock, clock == 0 ? 1000 : 0);                           // the time of day is only right to a millisecond
    return t.s > m.s || (t.s == m.s && t.ns >= m.ns);
}

static uint64_t start(uint64_t entry, uint64_t argument = 0) {
    uint64_t thread = 0;
    EXPECT_EQ(sce<"scePthreadCreate">(&thread, kNull, entry, argument, "worker"), 0);
    return thread;
}
static uint64_t result_of(uint64_t thread) {
    uint64_t result = 0xBAD;
    EXPECT_EQ(sce<"scePthreadJoin">(thread, &result), 0);
    return result;
}
template <class F> static bool soon(F&& come) {                                        // generous: only a mistake takes this long
    for (int i = 0; i < 200; ++i) { if (come()) return true; std::this_thread::yield(); }
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < until) { if (come()) return true; std::this_thread::sleep_for(std::chrono::microseconds(200)); }
    return false;
}
static bool asleep(uint64_t thread) {
    sys::Pthread* const t = sys::from_handle(thread);
    if (!t) return false;
    std::lock_guard lock(t->parking);
    return t->asleep;
}

// Eight at once: they begin when all are there.
static std::atomic<int> g_here{0};
static void meet() { ++g_here; EXPECT(soon([] { return g_here >= kThreads; })); }
template <class While> static void together(uint64_t entry, While&& meanwhile) {
    g_here = 0;
    uint64_t threads[kThreads];
    for (int i = 0; i < kThreads; ++i) threads[i] = start(entry, uint64_t(i));
    meanwhile(threads);
    for (const uint64_t t : threads) result_of(t);
}
static void together(uint64_t entry) { together(entry, [](const uint64_t*) {}); }
// Somebody who asks threads to come back from their waits, for as long as they do not say that they are done.
static std::atomic<int> g_done{0};
static void disturb(const uint64_t* threads) {
    while (g_done < kThreads) {
        for (int i = 0; i < kThreads; ++i) if (sys::Pthread* const t = sys::from_handle(threads[i])) sys::interrupt(*t);
        std::this_thread::yield();
    }
}

static uint64_t g_mutex = 0, g_cond = 0, g_lock = 0, g_barrier = 0, g_spin = 0;
static uint64_t g_counter = 0, g_shadow = 0;                                           // plain numbers, on purpose: only the lock keeps them right
static std::atomic<uint32_t> g_flag{0}, g_successes{0};

static uint64_t mutex_of_type(int32_t type) {
    uint64_t attr = 0, mutex = 0;
    int32_t told = 0;
    CHECK_EQ(sce<"scePthreadMutexattrInit">(&attr), 0);
    CHECK_EQ(sce<"scePthreadMutexattrSettype">(&attr, type), 0);
    CHECK(sce<"scePthreadMutexattrGettype">(&attr, &told) == 0 && told == type);
    CHECK_EQ(sce<"scePthreadMutexInit">(&mutex, &attr, "a mutex"), 0);
    CHECK_EQ(sce<"scePthreadMutexattrDestroy">(&attr), 0);
    CHECK_EQ(attr, 0u);
    return mutex;
}

// ------------------------------------------------------------------------------------------------ mutexes
TEST_CASE(mutex_rules) {
    static const uint64_t others_unlock = guest::function<[](X64Context&) { EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), kNotOwner); }>();
    for (int32_t type = 1; type <= 4; ++type) {
        g_mutex = mutex_of_type(type);
        CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), kNotOwner);
        CHECK_EQ(sce<"scePthreadMutexIsowned">(&g_mutex), 0);
        CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        CHECK_EQ(sce<"scePthreadMutexIsowned">(&g_mutex), 1);
        const bool again = type == 2;
        CHECK_EQ(sce<"scePthreadMutexTrylock">(&g_mutex), again ? 0 : kBusy);
        if (type != 3) CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), again ? 0 : kDead);
        CHECK_EQ(sce<"scePthreadMutexTimedlock">(&g_mutex, 100), again ? 0 : kLate);   // the time is waited for, whatever the type
        if (again) for (int i = 0; i < 3; ++i) { result_of(start(others_unlock)); CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0); }
        result_of(start(others_unlock));
        CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), kBusy);
        CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), kNotOwner);
        CHECK_EQ(posix<"pthread_mutex_destroy">(&g_mutex), 0);
        CHECK_EQ(g_mutex, 2u);
        CHECK(posix<"pthread_mutex_destroy">(&g_mutex) == kEINVAL && posix<"pthread_mutex_lock">(&g_mutex) == kEINVAL && posix<"pthread_mutex_unlock">(&g_mutex) == kEINVAL);
    }
    // static initialisers
    int32_t loops = -1;
    g_mutex = 0;
    CHECK_EQ(posix<"pthread_mutex_unlock">(&g_mutex), kEPERM);
    CHECK_EQ(posix<"pthread_mutex_destroy">(&g_mutex), 0);
    CHECK(posix<"pthread_mutex_lock">(&g_mutex) == 0 && posix<"pthread_mutex_lock">(&g_mutex) == kEDEADLK && posix<"pthread_mutex_unlock">(&g_mutex) == 0);
    CHECK(posix<"pthread_mutex_getspinloops_np">(&g_mutex, &loops) == 0 && loops == 0);
    CHECK_EQ(posix<"pthread_mutex_destroy">(&g_mutex), 0);
    g_mutex = 1;
    CHECK(posix<"pthread_mutex_trylock">(&g_mutex) == 0 && posix<"pthread_mutex_trylock">(&g_mutex) == kEBUSY && posix<"pthread_mutex_unlock">(&g_mutex) == 0);
    CHECK(posix<"pthread_mutex_getspinloops_np">(&g_mutex, &loops) == 0 && loops == 2000);
    CHECK_EQ(posix<"pthread_mutex_destroy">(&g_mutex), 0);
    CHECK_EQ(sce<"scePthreadMutexLock">(kNull), kBad);
    // attributes
    uint64_t attr = 0;
    int32_t v = -1;
    CHECK_EQ(posix<"pthread_mutexattr_settype">(&attr, 1), kEINVAL);
    CHECK(posix<"pthread_mutexattr_init">(&attr) == 0 && posix<"pthread_mutexattr_gettype">(&attr, &v) == 0 && v == 1);
    CHECK(posix<"pthread_mutexattr_settype">(&attr, 0) == kEINVAL && posix<"pthread_mutexattr_settype">(&attr, 5) == kEINVAL);
    CHECK(posix<"pthread_mutexattr_getprioceiling">(&attr, &v) == kEINVAL && posix<"pthread_mutexattr_setprotocol">(&attr, 2) == 0);
    CHECK(posix<"pthread_mutexattr_getprioceiling">(&attr, &v) == 0 && v == 767 && posix<"pthread_mutexattr_setprioceiling">(&attr, 300) == 0);
    CHECK_EQ(posix<"pthread_mutex_init">(&g_mutex, &attr), 0);
    CHECK(posix<"pthread_mutex_setprioceiling">(&g_mutex, 400, &v) == 0 && v == 300 && posix<"pthread_mutex_getprioceiling">(&g_mutex, &v) == 0 && v == 400);
    CHECK(posix<"pthread_mutex_destroy">(&g_mutex) == 0 && posix<"pthread_mutexattr_destroy">(&attr) == 0 && posix<"pthread_mutexattr_destroy">(&attr) == kEINVAL);
}

TEST_CASE(mutex_with_eight) {
    static constexpr int kTimes = 100;
    const uint64_t counts = guest::function<[](X64Context& c) {
        const uint64_t me = c.r[RDI];
        meet();
        for (int i = 0; i < kTimes; ++i) {
            if (!(me & 1)) EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
            else while (sce<"scePthreadMutexTrylock">(&g_mutex) != 0) {                // half of them try, and wait with a limit in between
                EXPECT_EQ(sce<"scePthreadMutexTimedlock">(&g_mutex, 20'000'000), 0);
                EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
            }
            ++g_counter;
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        }
    }>();
    const uint64_t twice = guest::function<[](X64Context&) {
        meet();
        for (int i = 0; i < kTimes; ++i) {
            EXPECT(sce<"scePthreadMutexLock">(&g_mutex) == 0 && sce<"scePthreadMutexLock">(&g_mutex) == 0);
            ++g_counter;
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
            ++g_shadow;                                                                // still its own
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        }
    }>();
    for (int32_t kind = -1; kind <= 4; ++kind) {                                       // -1 and 0: the static initialisers
        g_mutex = kind < 1 ? uint64_t(kind + 1) : mutex_of_type(kind);
        g_counter = 0;
        together(counts);
        CHECK_EQ(g_counter, uint64_t(kThreads * kTimes));
        if (kind == 2) {
            g_counter = g_shadow = 0;
            together(twice);
            CHECK(g_counter == uint64_t(kThreads * kTimes) && g_shadow == g_counter);
        }
        CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), 0);
    }
}

// Eight threads that are the first to use the same thing, sixty-four times. If two of them made an object each, both would be inside at the same moment sometimes.
static constexpr int kVariables = 64;
static uint64_t g_variables[kVariables], g_conditions[kVariables], g_locks[kVariables];
static uint32_t g_counts[kVariables];
TEST_CASE(static_initialisers) {
    for (int i = 0; i < kVariables; ++i) { g_variables[i] = uint64_t(i & 1); g_conditions[i] = g_locks[i] = 0; g_counts[i] = 0; }
    together(guest::function<[](X64Context&) {
        meet();
        for (int i = 0; i < kVariables; ++i) {
            EXPECT_EQ(sce<"scePthreadCondSignal">(&g_conditions[i]), 0);
            EXPECT_EQ(sce<"scePthreadRwlockWrlock">(&g_locks[i]), 0);
            EXPECT_EQ(sce<"scePthreadMutexLock">(&g_variables[i]), 0);
            ++g_counts[i];
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_variables[i]), 0);
            EXPECT_EQ(sce<"scePthreadRwlockUnlock">(&g_locks[i]), 0);
        }
    }>());
    std::set<uint64_t> objects;
    for (int i = 0; i < kVariables; ++i) {
        CHECK_EQ(g_counts[i], uint32_t(kThreads));
        for (const uint64_t object : {g_variables[i], g_conditions[i], g_locks[i]}) objects.insert(object);
        CHECK(sce<"scePthreadMutexDestroy">(&g_variables[i]) == 0 && sce<"scePthreadCondDestroy">(&g_conditions[i]) == 0 && sce<"scePthreadRwlockDestroy">(&g_locks[i]) == 0);
    }
    CHECK_EQ(objects.size(), size_t(3 * kVariables));
}

TEST_CASE(mutex_timeouts) {
    g_mutex = 0;
    g_flag = 0;
    CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
    result_of(start(guest::function<[](X64Context&) {
        const uint64_t before = now_us();
        EXPECT_EQ(sce<"scePthreadMutexTimedlock">(&g_mutex, 2000), kLate);
        const uint64_t took = now_us() - before;
        EXPECT(took >= 2000 && took < 10'000'000);
        const Timespec later = moment(0, 1500), past{1, 0}, wrong{1, -1};
        EXPECT_EQ(posix<"pthread_mutex_timedlock">(&g_mutex, &later), kETIMEDOUT);
        EXPECT(reached(0, later));
        EXPECT_EQ(posix<"pthread_mutex_timedlock">(&g_mutex, &past), kETIMEDOUT);
        EXPECT_EQ(posix<"pthread_mutex_timedlock">(&g_mutex, &wrong), kEINVAL);
        EXPECT_EQ(posix<"pthread_mutex_timedlock">(&g_mutex, kNull), kEINVAL);
        EXPECT_EQ(posix<"pthread_mutex_reltimedlock_np">(&g_mutex, 0), kETIMEDOUT);
    }>()));
    const uint64_t waits = start(guest::function<[](X64Context&) {
        EXPECT_EQ(sce<"scePthreadMutexTimedlock">(&g_mutex, 60'000'000), 0);
        const Timespec wrong{1, -1};
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        EXPECT_EQ(posix<"pthread_mutex_timedlock">(&g_mutex, &wrong), 0);              // nobody has it: the moment is not looked at
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    }>());
    CHECK(soon([&] { return asleep(waits); }));
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    result_of(waits);
    CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), 0);
}

// Some give up after next to no time and all are interrupted all the time, while others wait for ever: these must still be woken.
TEST_CASE(mutex_wakes_are_not_lost) {
    g_mutex = 0;
    g_counter = 0;
    g_successes = 0;
    g_done = 0;
    together(guest::function<[](X64Context& c) {
        const uint64_t me = c.r[RDI];
        meet();
        for (uint32_t i = 0; i < 100; ++i) {
            const int32_t error = me < 4 ? sce<"scePthreadMutexTimedlock">(&g_mutex, uint32_t(i * 7 % 40)) : sce<"scePthreadMutexLock">(&g_mutex);
            EXPECT(error == 0 || (me < 4 && error == kLate));
            if (error) continue;
            ++g_counter;
            ++g_successes;
            if (i % 16 == 0) std::this_thread::yield();                                // long enough for the others to go to sleep
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        }
        ++g_done;
    }>(), &disturb);
    CHECK_EQ(g_counter, uint64_t(g_successes));
    CHECK(g_successes >= 400);
    CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), 0);
}

// A wait of a millisecond is one, and not a tick of the host's clock (15.6 ms on Windows): titles wait like this many times a frame. The machine may be busy, so a quarter of them
// has to say it.
TEST_CASE(short_waits) {
    g_mutex = g_cond = 0;
    CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
    uint64_t took[21];
    for (uint64_t& t : took) {
        const uint64_t before = now_us();
        CHECK_EQ(sce<"scePthreadCondTimedwait">(&g_cond, &g_mutex, 1000), kLate);
        t = now_us() - before;
    }
    std::sort(std::begin(took), std::end(took));
    std::printf("  21 waits of 1000 us: %llu at least, %llu in the middle, %llu at most\n", (unsigned long long)took[0], (unsigned long long)took[10], (unsigned long long)took[20]);
    CHECK(took[0] >= 1000 && took[5] < 10'000);
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    CHECK(sce<"scePthreadMutexDestroy">(&g_mutex) == 0 && sce<"scePthreadCondDestroy">(&g_cond) == 0);
}

// ------------------------------------------------------------------------------------------------ condition variables
static std::string g_order;                                                            // under g_mutex
TEST_CASE(condition_rules) {
    g_mutex = g_cond = 0;
    CHECK_EQ(posix<"pthread_cond_wait">(&g_cond, &g_mutex), kEPERM);                    // nobody has ever locked that mutex
    CHECK_EQ(posix<"pthread_mutex_lock">(&g_mutex), 0);
    uint64_t before = now_us();
    CHECK_EQ(sce<"scePthreadCondTimedwait">(&g_cond, &g_mutex, 1500), kLate);
    CHECK(now_us() - before >= 1500 && now_us() - before < 10'000'000);
    CHECK_EQ(sce<"scePthreadMutexIsowned">(&g_mutex), 1);
    Timespec m = moment(0, 1000);
    const Timespec past{0, 0}, wrong{0, 1'000'000'000};
    CHECK_EQ(posix<"pthread_cond_timedwait">(&g_cond, &g_mutex, &m), kETIMEDOUT);
    CHECK(reached(0, m));
    CHECK_EQ(posix<"pthread_cond_timedwait">(&g_cond, &g_mutex, &past), kETIMEDOUT);
    CHECK(posix<"pthread_cond_timedwait">(&g_cond, &g_mutex, &wrong) == kEINVAL && posix<"pthread_cond_timedwait">(&g_cond, &g_mutex, kNull) == kEINVAL);
    // by the machine's clock
    uint64_t attr = 0, timed = 0;
    int32_t clock = -1;
    CHECK(posix<"pthread_condattr_init">(&attr) == 0 && posix<"pthread_condattr_getclock">(&attr, &clock) == 0 && clock == 0);
    CHECK(posix<"pthread_condattr_setclock">(&attr, 3) == kEINVAL && posix<"pthread_condattr_setclock">(&attr, 4) == 0);
    CHECK_EQ(posix<"pthread_cond_init">(&timed, &attr), 0);
    before = now_us();
    m = moment(4, 1500);
    CHECK_EQ(posix<"pthread_cond_timedwait">(&timed, &g_mutex, &m), kETIMEDOUT);
    CHECK(reached(4, m) && now_us() - before >= 1500 && now_us() - before < 10'000'000);
    CHECK(posix<"pthread_cond_destroy">(&timed) == 0 && posix<"pthread_condattr_destroy">(&attr) == 0);
    CHECK_EQ(posix<"pthread_cond_reltimedwait_np">(&g_cond, &g_mutex, 0), kETIMEDOUT);
    CHECK_EQ(posix<"pthread_mutex_unlock">(&g_mutex), 0);
    CHECK_EQ(posix<"pthread_cond_wait">(&g_cond, &g_mutex), kEPERM);
    CHECK_EQ(posix<"pthread_mutex_destroy">(&g_mutex), 0);
    CHECK_EQ(posix<"pthread_cond_wait">(&g_cond, &g_mutex), kEINVAL);
    CHECK(posix<"pthread_cond_destroy">(&g_cond) == 0 && g_cond == 1 && posix<"pthread_cond_destroy">(&g_cond) == kEINVAL && posix<"pthread_cond_signal">(&g_cond) == kEINVAL);

    // a recursive mutex is free while its owner waits, and locked as often as before afterwards
    g_mutex = mutex_of_type(2);
    g_cond = 0;
    g_flag = 0;
    for (int i = 0; i < 3; ++i) CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
    const uint64_t other = start(guest::function<[](X64Context&) {
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        g_flag = 1;
        EXPECT(sce<"scePthreadCondSignal">(&g_cond) == 0 && sce<"scePthreadMutexUnlock">(&g_mutex) == 0);
    }>());
    while (!g_flag) CHECK_EQ(sce<"scePthreadCondWait">(&g_cond, &g_mutex), 0);
    for (int i = 0; i < 3; ++i) CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), kNotOwner);
    result_of(other);
    CHECK(sce<"scePthreadMutexDestroy">(&g_mutex) == 0 && sce<"scePthreadCondDestroy">(&g_cond) == 0);
}

TEST_CASE(condition_order) {
    g_mutex = g_cond = 0;
    g_order.clear();
    const uint64_t waits = guest::function<[](X64Context& c) {
        const uint64_t me = c.r[RDI];
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        EXPECT_EQ(sce<"scePthreadCondWait">(&g_cond, &g_mutex), 0);
        g_order += char('0' + me);
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    }>();
    uint64_t threads[6];
    for (uint64_t i = 0; i < 6; ++i) { threads[i] = start(waits, i); CHECK(soon([&] { return asleep(threads[i]); })); }        // in the queue in this order
    const auto woken = [&](size_t n) {
        return soon([&] {
            CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
            const bool there = g_order.size() == n;
            CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
            return there;
        });
    };
    CHECK(sce<"scePthreadCondSignal">(&g_cond) == 0 && woken(1));                        // the one that has waited longest
    CHECK(sce<"scePthreadCondSignalto">(&g_cond, threads[3]) == 0 && woken(2));          // that one
    CHECK_EQ(sce<"scePthreadCondSignalto">(&g_cond, threads[3]), kernel_error(1));       // which does not wait any more
    CHECK_EQ(posix<"pthread_cond_signalto_np">(&g_cond, &g_cond), kESRCH);
    CHECK(sce<"scePthreadCondSignal">(&g_cond) == 0 && woken(3));
    CHECK_STR(g_order.c_str(), "031");
    CHECK(sce<"scePthreadCondBroadcast">(&g_cond) == 0 && woken(6));                     // all the others
    for (const uint64_t t : threads) result_of(t);
    CHECK_EQ(sce<"scePthreadCondSignal">(&g_cond), 0);                                   // nobody is there
    CHECK(sce<"scePthreadMutexDestroy">(&g_mutex) == 0 && sce<"scePthreadCondDestroy">(&g_cond) == 0);
}

// Four that make numbers and four that take them, over a shelf with room for three. Interrupted all the time; one of each kind waits with a short timeout.
static std::vector<uint64_t> g_shelf;
static uint64_t g_room = 0, g_taken = 0, g_sum = 0;
static constexpr uint64_t kEach = 60;
TEST_CASE(makers_and_takers) {
    g_mutex = g_cond = g_room = 0;
    g_taken = g_sum = 0;
    g_done = 0;
    g_shelf.clear();
    together(guest::function<[](X64Context& c) {
        const uint64_t me = c.r[RDI];
        const auto wait = [me](uint64_t* cond) {
            const int32_t error = me % 4 == 3 ? sce<"scePthreadCondTimedwait">(cond, &g_mutex, 30) : sce<"scePthreadCondWait">(cond, &g_mutex);
            EXPECT(error == 0 || (me % 4 == 3 && error == kLate));
        };
        meet();
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        if (me < 4) {
            for (uint64_t i = 1; i <= kEach; ++i) {
                while (g_shelf.size() == 3) wait(&g_room);
                g_shelf.push_back(me * kEach + i);
                EXPECT_EQ(sce<"scePthreadCondSignal">(&g_cond), 0);
            }
        } else {
            for (;;) {
                while (g_shelf.empty() && g_taken < 4 * kEach) wait(&g_cond);
                if (g_shelf.empty()) break;
                g_sum += g_shelf.back();
                g_shelf.pop_back();
                if (++g_taken == 4 * kEach) EXPECT_EQ(sce<"scePthreadCondBroadcast">(&g_cond), 0);          // the takers that wait find that there is no more
                EXPECT_EQ(sce<"scePthreadCondSignal">(&g_room), 0);
            }
        }
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        ++g_done;
    }>(), &disturb);
    CHECK_EQ(g_taken, 4 * kEach);
    CHECK_EQ(g_sum, 4 * kEach * (4 * kEach + 1) / 2);
    CHECK(sce<"scePthreadMutexDestroy">(&g_mutex) == 0 && sce<"scePthreadCondDestroy">(&g_cond) == 0 && sce<"scePthreadCondDestroy">(&g_room) == 0);
}

// ------------------------------------------------------------------------------------------------ reader-writer locks
TEST_CASE(rwlock_rules) {
    uint64_t attr = 0;
    int32_t type = -1;
    g_lock = 0;
    CHECK_EQ(posix<"pthread_rwlock_unlock">(&g_lock), kEINVAL);
    CHECK(posix<"pthread_rwlockattr_init">(&attr) == 0 && posix<"pthread_rwlockattr_settype_np">(&attr, 2) == 0 && posix<"pthread_rwlockattr_gettype_np">(&attr, &type) == 0 && type == 2);
    CHECK(posix<"pthread_rwlockattr_settype_np">(&attr, 3) == kEINVAL && sce<"scePthreadRwlockInit">(&g_lock, &attr, "lock") == 0 && posix<"pthread_rwlockattr_destroy">(&attr) == 0);
    CHECK_EQ(posix<"pthread_rwlock_unlock">(&g_lock), kEPERM);
    CHECK(sce<"scePthreadRwlockRdlock">(&g_lock) == 0 && sce<"scePthreadRwlockTryrdlock">(&g_lock) == 0 && sce<"scePthreadRwlockTrywrlock">(&g_lock) == kBusy);
    CHECK_EQ(sce<"scePthreadRwlockDestroy">(&g_lock), kBusy);
    CHECK(sce<"scePthreadRwlockUnlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == kNotOwner);
    CHECK(sce<"scePthreadRwlockWrlock">(&g_lock) == 0 && sce<"scePthreadRwlockTryrdlock">(&g_lock) == kBusy && sce<"scePthreadRwlockTrywrlock">(&g_lock) == kBusy);
    result_of(start(guest::function<[](X64Context&) {
        EXPECT_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), kNotOwner);
        uint64_t before = now_us();
        EXPECT_EQ(sce<"scePthreadRwlockTimedrdlock">(&g_lock, 1000), kLate);
        EXPECT(now_us() - before >= 1000);
        before = now_us();
        EXPECT_EQ(sce<"scePthreadRwlockTimedwrlock">(&g_lock, 1000), kLate);
        EXPECT(now_us() - before >= 1000);
        const Timespec past{1, 0}, wrong{-1, 0};
        EXPECT(posix<"pthread_rwlock_timedrdlock">(&g_lock, &past) == kETIMEDOUT && posix<"pthread_rwlock_timedwrlock">(&g_lock, &past) == kETIMEDOUT);
        EXPECT(posix<"pthread_rwlock_timedrdlock">(&g_lock, &wrong) == kEINVAL && posix<"pthread_rwlock_timedwrlock">(&g_lock, &wrong) == kEINVAL);
        EXPECT(posix<"pthread_rwlock_reltimedrdlock_np">(&g_lock, 0) == kETIMEDOUT && posix<"pthread_rwlock_reltimedwrlock_np">(&g_lock, 0) == kETIMEDOUT);
    }>()));
    CHECK_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), 0);

    // a writer that waits goes before readers that come later, but not before one that is a reader already
    CHECK_EQ(sce<"scePthreadRwlockRdlock">(&g_lock), 0);
    const uint64_t writer = start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadRwlockWrlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0); }>());
    CHECK(soon([&] { return asleep(writer); }));
    result_of(start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadRwlockTryrdlock">(&g_lock) == kBusy && sce<"scePthreadRwlockTimedrdlock">(&g_lock, 100) == kLate); }>()));
    CHECK(sce<"scePthreadRwlockRdlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0 && asleep(writer));
    CHECK_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), 0);
    result_of(writer);
    // one that gives up lets the readers in that it kept out
    CHECK_EQ(sce<"scePthreadRwlockRdlock">(&g_lock), 0);
    const uint64_t impatient = start(guest::function<[](X64Context&) { EXPECT_EQ(sce<"scePthreadRwlockTimedwrlock">(&g_lock, 5000), kLate); }>());
    CHECK(soon([&] { return asleep(impatient) || !sys::from_handle(impatient) || sys::from_handle(impatient)->finished; }));
    result_of(start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadRwlockRdlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0); }>()));
    result_of(impatient);
    CHECK_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), 0);
    CHECK(sce<"scePthreadRwlockDestroy">(&g_lock) == 0 && g_lock == 1 && sce<"scePthreadRwlockDestroy">(&g_lock) == kBad && sce<"scePthreadRwlockRdlock">(&g_lock) == kBad);
}

TEST_CASE(rwlock_with_eight) {
    // all inside at the same time: they meet there
    g_lock = 0;
    together(guest::function<[](X64Context&) { EXPECT_EQ(sce<"scePthreadRwlockRdlock">(&g_lock), 0); meet(); EXPECT_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), 0); }>());
    // writers change two numbers, and readers never see one without the other. Some do not wait long, and all are interrupted
    g_counter = g_shadow = 0;
    g_successes = 0;
    g_done = 0;
    together(guest::function<[](X64Context& c) {
        const uint64_t me = c.r[RDI];
        meet();
        for (uint32_t i = 0; i < 100; ++i) {
            const bool writes = (i + me) % 4 == 0, short_of_time = me % 4 == 1;
            const int32_t error = writes ? (short_of_time ? sce<"scePthreadRwlockTimedwrlock">(&g_lock, i % 30) : sce<"scePthreadRwlockWrlock">(&g_lock))
                                         : (short_of_time ? sce<"scePthreadRwlockTimedrdlock">(&g_lock, i % 30) : sce<"scePthreadRwlockRdlock">(&g_lock));
            EXPECT(error == 0 || (short_of_time && error == kLate));
            if (error) continue;
            if (writes) { ++g_counter; if (i % 16 == 0) std::this_thread::yield(); ++g_shadow; ++g_successes; }
            else EXPECT_EQ(g_counter, g_shadow);
            EXPECT_EQ(sce<"scePthreadRwlockUnlock">(&g_lock), 0);
        }
        ++g_done;
    }>(), &disturb);
    CHECK(g_counter == g_successes && g_shadow == g_counter && g_counter >= 150);
    CHECK_EQ(sce<"scePthreadRwlockDestroy">(&g_lock), 0);
}

// ------------------------------------------------------------------------------------------------ barriers and spin locks
static constexpr int kRounds = 25;
static std::atomic<int> g_arrived[kRounds], g_last[kRounds];
TEST_CASE(barriers) {
    CHECK_EQ(sce<"scePthreadBarrierInit">(&g_barrier, kNull, 0, "none"), kBad);
    CHECK_EQ(sce<"scePthreadBarrierInit">(&g_barrier, kNull, kThreads, "barrier"), 0);
    for (int i = 0; i < kRounds; ++i) g_arrived[i] = g_last[i] = 0;
    together(guest::function<[](X64Context&) {
        for (int i = 0; i < kRounds; ++i) {
            ++g_arrived[i];
            const int32_t r = i & 1 ? posix<"pthread_barrier_wait">(&g_barrier) : sce<"scePthreadBarrierWait">(&g_barrier);
            EXPECT(r == 0 || r == -1);
            EXPECT_EQ(g_arrived[i].load(), kThreads);                                  // nobody goes on before all are there
            if (r) ++g_last[i];
        }
    }>());
    for (const auto& n : g_last) CHECK_EQ(n.load(), 1);
    CHECK_EQ(sce<"scePthreadBarrierDestroy">(&g_barrier), 0);
    CHECK_EQ(posix<"pthread_barrier_wait">(&g_barrier), kEINVAL);
    CHECK_EQ(posix<"pthread_barrier_init">(&g_barrier, kNull, 2), 0);
    const uint64_t waits = start(guest::function<[](X64Context&) { EXPECT(posix<"pthread_barrier_wait">(&g_barrier) <= 0); }>());
    CHECK(soon([&] { return asleep(waits); }));
    CHECK_EQ(posix<"pthread_barrier_destroy">(&g_barrier), kEBUSY);
    CHECK_EQ(posix<"pthread_barrier_wait">(&g_barrier), -1);
    result_of(waits);
    CHECK_EQ(posix<"pthread_barrier_destroy">(&g_barrier), 0);
}

TEST_CASE(spin_locks) {
    CHECK_EQ(posix<"pthread_spin_init">(&g_spin, 1), kEINVAL);
    CHECK_EQ(posix<"pthread_spin_init">(&g_spin, 0), 0);
    g_counter = 0;
    together(guest::function<[](X64Context&) {
        meet();
        for (int i = 0; i < 100; ++i) { EXPECT_EQ(posix<"pthread_spin_lock">(&g_spin), 0); ++g_counter; EXPECT_EQ(posix<"pthread_spin_unlock">(&g_spin), 0); }
    }>());
    CHECK_EQ(g_counter, uint64_t(kThreads * 100));
    CHECK(posix<"pthread_spin_trylock">(&g_spin) == 0 && posix<"pthread_spin_trylock">(&g_spin) == kEBUSY && posix<"pthread_spin_unlock">(&g_spin) == 0);
    CHECK(posix<"pthread_spin_destroy">(&g_spin) == 0 && posix<"pthread_spin_lock">(&g_spin) == kEINVAL);
}

static void everything() {
    mutex_rules(); mutex_with_eight(); static_initialisers(); mutex_timeouts(); mutex_wakes_are_not_lost(); condition_rules(); condition_order(); makers_and_takers(); rwlock_rules();
    rwlock_with_eight(); barriers(); spin_locks();
}

TEST_MAIN_BEGIN
    add_system();
    RUN(mutex_rules); RUN(mutex_with_eight); RUN(static_initialisers); RUN(mutex_timeouts); RUN(mutex_wakes_are_not_lost); RUN(condition_rules); RUN(condition_order);
    RUN(short_waits); RUN(makers_and_takers); RUN(rwlock_rules); RUN(rwlock_with_eight); RUN(barriers); RUN(spin_locks);
    const auto begun = std::chrono::steady_clock::now();
    int rounds = 1;
    while (rounds < 100 && !nue_test::failures()) { everything(); ++rounds; }
    std::printf("  %d rounds, %lld ms\n", rounds, (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count());
    // what an uncontended lock and unlock cost, for the log
    g_mutex = 0;
    const uint64_t before = now_us();
    for (int i = 0; i < 100'000; ++i) { sce<"scePthreadMutexLock">(&g_mutex); sce<"scePthreadMutexUnlock">(&g_mutex); }
    std::printf("  lock and unlock, from the guest: %llu ns\n", (unsigned long long)((now_us() - before) / 100));
TEST_MAIN_END
