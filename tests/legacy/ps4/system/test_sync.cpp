// The kernel's semaphores and event flags, POSIX semaphores with and without names, and _umtx_op: their rules and errors; who is served first; timeouts and
// what they tell; cancelling and deleting while others wait; and eight threads that hand things to each other while somebody interrupts them all the time.
// Functions are called as a title calls them: by NID, through the tables. Everything runs many times in one process.
#include "nue_test.h"
#include "support/guest.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "threads/pthread.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace nue::legacy::ps4;
namespace sys = nue::legacy::ps4::system;

// The harness counts without a lock. Here threads check, too.
static std::mutex g_checking;
#undef CHECK
#undef CHECK_EQ
#define CHECK(cond) do { const bool good_ = (cond); std::lock_guard checking_(g_checking); ++nue_test::checks(); \
    if (!good_) { ++nue_test::failures(); std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { const auto va_ = (a); const auto vb_ = (b); std::lock_guard checking_(g_checking); ++nue_test::checks(); \
    if (!(va_ == vb_)) { ++nue_test::failures(); \
        std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, (long long)va_, (long long)vb_); } } while (0)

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
// What a function with a POSIX name says: 0, or its errno.
template <Text Name, class... A> static int32_t error_of(A... a) {
    services().set_errno(0);
    const int32_t result = posix<Name>(a...);
    CHECK(result == 0 || result == -1);
    CHECK_EQ(services().get_errno() != 0, result != 0);
    return services().get_errno();
}

static constexpr uint64_t kNull = 0;
static constexpr int kThreads = 8;
static constexpr int32_t kBad = kernel_error(kEINVAL), kBusy = kernel_error(kEBUSY), kLate = kernel_error(kETIMEDOUT), kUnknown = kernel_error(kESRCH);
static constexpr int32_t kGone = kernel_error(kEACCES), kCanceled = kernel_error(kECANCELED);
struct Timespec { int64_t s, ns; };

static uint64_t now_us() { return sce<"sceKernelGetProcessTime", uint64_t>(); }
static Timespec moment(int64_t microseconds) {                                         // from now, by the time of day
    Timespec t{};
    CHECK_EQ(sce<"sceKernelClockGettime">(0, &t), 0);
    const int64_t ns = t.ns + microseconds * 1000;
    return {t.s + ns / 1'000'000'000, ns % 1'000'000'000};
}
static uint64_t start(uint64_t entry, uint64_t argument = 0) {
    uint64_t thread = 0;
    CHECK_EQ(sce<"scePthreadCreate">(&thread, kNull, entry, argument, "worker"), 0);
    return thread;
}
static uint64_t result_of(uint64_t thread) {
    uint64_t result = 0xBAD;
    CHECK_EQ(sce<"scePthreadJoin">(thread, &result), 0);
    return result;
}
template <class F> static bool soon(F&& come) {                                        // generous: only a mistake takes this long
    const auto begun = std::chrono::steady_clock::now();
    for (;;) {
        if (come()) return true;
        const auto took = std::chrono::steady_clock::now() - begun;
        if (took > std::chrono::seconds(30)) return false;
        if (took < std::chrono::milliseconds(20)) std::this_thread::yield();           // the shortest sleep on Windows is as long as this
        else std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
static bool asleep(uint64_t thread) {
    sys::Pthread* const t = sys::from_handle(thread);
    if (!t) return false;
    std::lock_guard lock(t->parking);
    return t->asleep;
}
// The numbers of threads, in the order in which they say them.
static std::mutex g_noting;
static std::vector<int> g_noted;
static void note(int who) { std::lock_guard lock(g_noting); g_noted.push_back(who); }
static bool noted(const std::vector<int>& expected) { return soon([&] { std::lock_guard lock(g_noting); return g_noted == expected; }); }
static bool noted_so_many(size_t n) { return soon([&] { std::lock_guard lock(g_noting); return g_noted.size() == n; }); }
static void forget_notes() { std::lock_guard lock(g_noting); g_noted.clear(); }
static std::vector<uint64_t> start_waiting(uint64_t entry, int n) {                    // each one when the one before it waits
    std::vector<uint64_t> threads;
    for (int i = 0; i < n; ++i) {
        const uint64_t t = threads.emplace_back(start(entry, uint64_t(i)));
        CHECK(soon([t] { return asleep(t); }));
    }
    return threads;
}
static void join_all(const std::vector<uint64_t>& threads) { for (const uint64_t t : threads) result_of(t); }

// Eight at once. Somebody asks them to come back from their waits, for as long as they do not say that they are done.
static std::atomic<int> g_here{0}, g_done{0};
static void meet() { ++g_here; CHECK(soon([] { return g_here >= kThreads; })); }
static void together(uint64_t entry) {
    g_here = g_done = 0;
    uint64_t threads[kThreads];
    for (int i = 0; i < kThreads; ++i) threads[i] = start(entry, uint64_t(i));
    while (g_done < kThreads) {
        for (const uint64_t t : threads) if (sys::Pthread* const p = sys::from_handle(t)) sys::interrupt(*p);
        std::this_thread::yield();
    }
    for (const uint64_t t : threads) result_of(t);
}

static uint64_t g_sema = 0, g_flag = 0, g_sem = 0;
static std::atomic<uint32_t> g_successes{0};

// ------------------------------------------------------------------------------------------------ the kernel's semaphores
static int32_t new_sema(uint32_t attributes, int32_t initial, int32_t most) {
    return sce<"sceKernelCreateSema">(&g_sema, "units", attributes, initial, most, kNull);
}
static int32_t new_flag(uint32_t attributes, uint64_t bits) { return sce<"sceKernelCreateEventFlag">(&g_flag, "bits", attributes, bits, kNull); }

TEST_CASE(sema_rules) {
    g_sema = ~uint64_t(0);
    CHECK_EQ(new_sema(1, 2, 5), 0);
    CHECK(g_sema != 0 && g_sema < 0x80000000u);                                        // titles that keep 32 bits of it are right, too
    CHECK(sce<"sceKernelPollSema">(g_sema, 3) == kBusy && sce<"sceKernelPollSema">(g_sema, 2) == 0 && sce<"sceKernelPollSema">(g_sema, 1) == kBusy);
    CHECK(sce<"sceKernelPollSema">(g_sema, 0) == kBad && sce<"sceKernelPollSema">(g_sema, 6) == kBad);
    CHECK(sce<"sceKernelWaitSema">(g_sema, 0, kNull) == kBad && sce<"sceKernelWaitSema">(g_sema, 6, kNull) == kBad);
    CHECK(sce<"sceKernelSignalSema">(g_sema, 0) == kBad && sce<"sceKernelSignalSema">(g_sema, 6) == kBad && sce<"sceKernelSignalSema">(g_sema, 5) == 0);
    CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 1), kBad);                             // it is full
    uint32_t time = 5000;
    CHECK(sce<"sceKernelWaitSema">(g_sema, 5, &time) == 0 && time == 5000);
    int32_t waiting = -1;
    CHECK(sce<"sceKernelCancelSema">(g_sema, -1, &waiting) == 0 && waiting == 0 && sce<"sceKernelCancelSema">(g_sema, 6, kNull) == kBad);
    CHECK(sce<"sceKernelPollSema">(g_sema, 3) == kBusy && sce<"sceKernelPollSema">(g_sema, 2) == 0);                       // what it began with
    const uint64_t old = g_sema;
    CHECK_EQ(sce<"sceKernelDeleteSema">(old), 0);
    CHECK(sce<"sceKernelDeleteSema">(old) == kUnknown && sce<"sceKernelPollSema">(old, 1) == kUnknown && sce<"sceKernelSignalSema">(old, 1) == kUnknown);
    CHECK(sce<"sceKernelWaitSema">(old, 1, kNull) == kUnknown && sce<"sceKernelCancelSema">(old, 0, kNull) == kUnknown);
    CHECK(sce<"sceKernelWaitSema">(kNull, 1, kNull) == kUnknown && sce<"sceKernelWaitSema">(~uint64_t(0), 1, kNull) == kUnknown);
    // what cannot be made
    CHECK(new_sema(3, 0, 1) == kBad && new_sema(4, 0, 1) == kBad && new_sema(1, -1, 1) == kBad && new_sema(1, 0, 0) == kBad && new_sema(1, 2, 1) == kBad);
    CHECK_EQ(sce<"sceKernelCreateSema">(&g_sema, kNull, 1, 0, 1, kNull), kBad);
    CHECK_EQ(sce<"sceKernelCreateSema">(&g_sema, "a name of exactly 32 characters.", 1, 0, 1, kNull), kernel_error(kENAMETOOLONG));
    // by its name
    uint64_t made = 0, opened = 0;
    CHECK_EQ(sce<"sceKernelOpenSema">(&opened, "shared"), kernel_error(kENOENT));
    CHECK_EQ(sce<"sceKernelCreateSema">(&made, "shared", 0x101, 0, 3, kNull), 0);
    CHECK(sce<"sceKernelOpenSema">(&opened, "shared") == 0 && opened != made);
    CHECK(sce<"sceKernelSignalSema">(made, 1) == 0 && sce<"sceKernelPollSema">(opened, 1) == 0 && sce<"sceKernelPollSema">(made, 1) == kBusy);
    CHECK(sce<"sceKernelCloseSema">(made) == 0 && sce<"sceKernelCloseSema">(made) == kUnknown && sce<"sceKernelSignalSema">(opened, 1) == 0);
    CHECK(sce<"sceKernelDeleteSema">(opened) == 0 && sce<"sceKernelOpenSema">(&opened, "shared") == kernel_error(kENOENT));
}

// Six threads with priorities of their own begin to wait one after the other, and one unit at a time comes.
enum Kind { kSemaphore, kEventFlag, kPosixSemaphore };
static Kind g_kind = kSemaphore;
static void take_one() {
    uint64_t seen = 0;
    if (g_kind == kSemaphore) CHECK_EQ(sce<"sceKernelWaitSema">(g_sema, 1, kNull), 0);
    if (g_kind == kEventFlag) { CHECK_EQ(sce<"sceKernelWaitEventFlag">(g_flag, uint64_t(4), 0x21, &seen, kNull), 0); CHECK_EQ(seen, uint64_t(6)); }
    if (g_kind == kPosixSemaphore) CHECK_EQ(posix<"sem_wait">(&g_sem), 0);
}
static void give_one() {
    if (g_kind == kSemaphore) CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 1), 0);
    if (g_kind == kEventFlag) CHECK_EQ(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(6)), 0);
    if (g_kind == kPosixSemaphore) CHECK_EQ(posix<"sem_post">(&g_sem), 0);
}
static void served(Kind kind, const std::vector<int>& order) {
    static constexpr int32_t kPriorities[6] = {700, 500, 700, 300, 500, 300};
    static const uint64_t waits = guest::function<[](X64Context& c) {
        const int me = int(c.r[RDI]);
        CHECK_EQ(sce<"scePthreadSetprio">(sce<"scePthreadSelf", uint64_t>(), kPriorities[me]), 0);
        take_one();
        note(me);
    }>();
    g_kind = kind;
    forget_notes();
    const std::vector<uint64_t> threads = start_waiting(waits, 6);
    std::vector<int> expected;
    for (const int next : order) {
        give_one();
        expected.push_back(next);
        CHECK(noted(expected));
    }
    join_all(threads);
}
TEST_CASE(who_is_first) {
    const std::vector<int> in_order = {0, 1, 2, 3, 4, 5}, by_priority = {3, 5, 1, 4, 0, 2};
    for (const uint32_t attribute : {1u, 2u}) {
        const std::vector<int>& expected = attribute == 1 ? in_order : by_priority;
        CHECK_EQ(new_sema(attribute, 0, 1), 0);
        served(kSemaphore, expected);
        CHECK_EQ(sce<"sceKernelDeleteSema">(g_sema), 0);
        CHECK_EQ(new_flag(attribute | 0x20, 2), 0);
        served(kEventFlag, expected);
        CHECK_EQ(sce<"sceKernelDeleteEventFlag">(g_flag), 0);
    }
    CHECK_EQ(posix<"sem_init">(&g_sem, 0, 0u), 0);
    served(kPosixSemaphore, in_order);
    CHECK_EQ(posix<"sem_destroy">(&g_sem), 0);
}

TEST_CASE(sema_units) {
    CHECK_EQ(new_sema(1, 0, 10), 0);
    forget_notes();
    const std::vector<uint64_t> threads = start_waiting(guest::function<[](X64Context& c) {
        const int32_t needs[3] = {3, 1, 2}, me = int32_t(c.r[RDI]);
        CHECK_EQ(sce<"sceKernelWaitSema">(g_sema, needs[me], kNull), 0);
        note(me);
    }>(), 3);
    CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 2), 0);                                // not enough for the first; the second takes one
    CHECK(noted({1}) && sce<"sceKernelPollSema">(g_sema, 2) == kBusy);
    CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 1), 0);
    CHECK(noted({1, 2}));
    CHECK(sce<"sceKernelSignalSema">(g_sema, 2) == 0 && sce<"sceKernelPollSema">(g_sema, 1) == 0);        // there for anybody that needs no more
    CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 2), 0);
    CHECK(noted({1, 2, 0}) && sce<"sceKernelPollSema">(g_sema, 1) == kBusy);
    join_all(threads);
    CHECK_EQ(sce<"sceKernelDeleteSema">(g_sema), 0);
}

// ------------------------------------------------------------------------------------------------ timeouts, cancelling, deleting: both kinds of object
static int32_t wait_for(bool flag, uint32_t* time, uint64_t* seen) {
    return flag ? sce<"sceKernelWaitEventFlag">(g_flag, uint64_t(0x100), 1, seen, time) : sce<"sceKernelWaitSema">(g_sema, 1, time);
}
TEST_CASE(timeouts) {
    CHECK(new_sema(2, 0, 4) == 0 && new_flag(0x20, 3) == 0);
    for (const bool flag : {false, true}) {
        uint32_t time = 1500;
        uint64_t seen = 0;
        const uint64_t before = now_us();
        CHECK(wait_for(flag, &time, &seen) == kLate && time == 0);
        CHECK(now_us() - before >= 1500 && now_us() - before < 10'000'000);
        CHECK(!flag || seen == 3);
        CHECK(wait_for(flag, &time, &seen) == kLate && time == 0);                     // no time at all: only a look
        static std::atomic<uint32_t> left;
        const uint64_t t = start(guest::function<[](X64Context& c) {
            uint32_t minute = 60'000'000;
            uint64_t got = 0;
            CHECK_EQ(wait_for(c.r[RDI] != 0, &minute, &got), 0);
            left = minute;
        }>(), flag);
        CHECK(soon([t] { return asleep(t); }));
        const uint64_t slept = now_us();
        while (now_us() - slept < 2000) std::this_thread::yield();
        CHECK_EQ(flag ? sce<"sceKernelSetEventFlag">(g_flag, uint64_t(0x100)) : sce<"sceKernelSignalSema">(g_sema, 1), 0);
        result_of(t);
        CHECK(left > 0 && left <= 60'000'000 - 2000);
    }
    CHECK(sce<"sceKernelDeleteSema">(g_sema) == 0 && sce<"sceKernelDeleteEventFlag">(g_flag) == 0);
}

static std::atomic<int32_t> g_answer{0};
TEST_CASE(cancelled_and_deleted) {
    static const uint64_t waits = guest::function<[](X64Context& c) {
        const bool flag = (c.r[RDI] & 8) != 0;                                         // read now: calls use the register
        uint64_t seen = 0;
        CHECK_EQ(wait_for(flag, nullptr, &seen), int32_t(g_answer));
        CHECK(!flag || seen == (g_answer == kGone ? 0x30u : 0x40u));
    }>();
    static const uint64_t waits_for_flag = guest::function<[](X64Context& c) { c.r[RDI] |= 8; guest::call(c, waits); }>();
    for (const bool flag : {false, true}) {
        CHECK_EQ(new_sema(1, 0, 4), 0);
        CHECK_EQ(new_flag(0x20, 0x30), 0);
        g_answer = kGone;
        std::vector<uint64_t> threads = start_waiting(flag ? waits_for_flag : waits, 3);
        CHECK_EQ(flag ? sce<"sceKernelDeleteEventFlag">(g_flag) : sce<"sceKernelDeleteSema">(g_sema), 0);
        join_all(threads);
        CHECK_EQ(wait_for(flag, nullptr, nullptr), kUnknown);
        CHECK_EQ(flag ? new_flag(0x20, 0x30) : new_sema(1, 0, 4), 0);
        g_answer = kCanceled;
        threads = start_waiting(flag ? waits_for_flag : waits, 3);
        int32_t waiting = 0;
        CHECK_EQ(flag ? sce<"sceKernelCancelEventFlag">(g_flag, uint64_t(0x40), &waiting) : sce<"sceKernelCancelSema">(g_sema, 2, &waiting), 0);
        CHECK_EQ(waiting, 3);
        join_all(threads);
        if (!flag) CHECK(sce<"sceKernelPollSema">(g_sema, 3) == kBusy && sce<"sceKernelPollSema">(g_sema, 2) == 0);
        CHECK(sce<"sceKernelDeleteSema">(g_sema) == 0 && sce<"sceKernelDeleteEventFlag">(g_flag) == 0);
    }
}

// ------------------------------------------------------------------------------------------------ event flags
static int32_t poll_flag(uint64_t pattern, uint32_t mode, uint64_t& seen) { return sce<"sceKernelPollEventFlag">(g_flag, pattern, mode, &seen); }

TEST_CASE(flag_rules) {
    uint64_t seen = 0, bits = 0;
    CHECK_EQ(new_flag(0, 0xF0), 0);
    CHECK(poll_flag(0x30, 1, seen) == 0 && seen == 0xF0 && poll_flag(0x31, 1, seen) == kBusy);
    CHECK(poll_flag(0x31, 2, seen) == 0 && poll_flag(0x0F, 2, seen) == kBusy);
    CHECK(poll_flag(0x10, 0x21, seen) == 0 && seen == 0xF0 && poll_flag(0x80, 1, seen) == 0 && seen == 0xE0);              // that bit went, after the look
    CHECK(sce<"sceKernelClearEventFlag">(g_flag, uint64_t(0x60)) == 0 && poll_flag(0x40, 1, seen) == 0 && seen == 0x60);   // what it is given stays
    CHECK(poll_flag(0x40, 0x12, seen) == 0 && poll_flag(0x60, 2, seen) == kBusy && seen == 0);
    CHECK(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(1) << 63) == 0 && sce<"sceKernelSetEventFlag">(g_flag, uint64_t(1)) == 0);
    CHECK(sce<"sceKernelWaitEventFlag">(g_flag, uint64_t(1) << 63 | 1, 0x11, &bits, kNull) == 0 && bits == (uint64_t(1) << 63 | 1));
    for (const uint32_t mode : {0u, 3u, 0x10u, 0x41u, 0x101u}) CHECK_EQ(poll_flag(1, mode, seen), kBad);
    CHECK(poll_flag(0, 1, seen) == kBad && sce<"sceKernelWaitEventFlag">(g_flag, kNull, 1, kNull, kNull) == kBad);
    CHECK_EQ(sce<"sceKernelDeleteEventFlag">(g_flag), 0);
    CHECK(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(1)) == kUnknown && sce<"sceKernelClearEventFlag">(g_flag, kNull) == kUnknown);
    CHECK_EQ(poll_flag(1, 1, seen), kUnknown);
    CHECK(new_flag(3, 0) == kBad && new_flag(0x30, 0) == kBad && new_flag(0x40, 0) == kBad && new_flag(4, 0) == kBad);
    CHECK_EQ(sce<"sceKernelCreateEventFlag">(&g_flag, kNull, 0, kNull, kNull), kBad);
    // by its name: the second to make it gets the first one's
    uint64_t made = 0, again = 0, opened = 0;
    CHECK_EQ(sce<"sceKernelCreateEventFlag">(&made, "shared", 0x120, uint64_t(5), kNull), 0);
    CHECK_EQ(sce<"sceKernelCreateEventFlag">(&again, "shared", 0x120, kNull, kNull), 0);
    CHECK_EQ(sce<"sceKernelOpenEventFlag">(&opened, "shared"), 0);
    CHECK(sce<"sceKernelPollEventFlag">(again, uint64_t(1), 0x21, kNull) == 0 && sce<"sceKernelPollEventFlag">(opened, uint64_t(1), 1, kNull) == kBusy);
    CHECK(sce<"sceKernelDeleteEventFlag">(made) == 0 && sce<"sceKernelWaitEventFlag">(opened, uint64_t(4), 1, kNull, kNull) == kGone);
    CHECK(sce<"sceKernelCloseEventFlag">(opened) == 0 && sce<"sceKernelCloseEventFlag">(again) == 0 && sce<"sceKernelCloseEventFlag">(again) == kUnknown);
    CHECK_EQ(sce<"sceKernelOpenEventFlag">(&opened, "shared"), kernel_error(kENOENT));
}

TEST_CASE(flag_waiters) {
    static const uint64_t waits = guest::function<[](X64Context& c) {                  // the same bit: whoever is first and clears it leaves the others waiting
        const uint32_t modes[4] = {0x01, 0x22, 0x01, 0x12};
        const uint64_t patterns[4] = {0x03, 0x05, 0x04, 0x0C};
        const int me = int(c.r[RDI]);
        uint64_t seen = 0;
        CHECK_EQ(sce<"sceKernelWaitEventFlag">(g_flag, patterns[me], modes[me], &seen, kNull), 0);
        CHECK_EQ(seen, uint64_t(me == 0 ? 0x43 : me == 1 ? 0x44 : me == 2 ? 0x46 : 0x46));
        note(me);
    }>();
    CHECK_EQ(new_flag(0x21, 0x40), 0);
    forget_notes();
    const std::vector<uint64_t> threads = start_waiting(waits, 4);
    CHECK_EQ(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(4)), 0);                    // the second takes both bits of its pattern away; 0x40 is left
    CHECK(noted({1}) && asleep(threads[2]) && asleep(threads[3]));
    CHECK_EQ(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(6)), 0);                    // the third leaves all as it is, the fourth nothing
    CHECK(noted_so_many(3));
    uint64_t seen = 1;
    CHECK(poll_flag(0x40, 1, seen) == kBusy && seen == 0);
    CHECK_EQ(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(0x43)), 0);
    CHECK(noted_so_many(4));
    join_all(threads);
    CHECK_EQ(sce<"sceKernelDeleteEventFlag">(g_flag), 0);
    // one that is for a single thread
    CHECK_EQ(new_flag(0x10, 0), 0);
    const uint64_t t = start(guest::function<[](X64Context&) { CHECK_EQ(sce<"sceKernelWaitEventFlag">(g_flag, uint64_t(1), 1, kNull, kNull), 0); }>());
    CHECK(soon([t] { return asleep(t); }));
    CHECK_EQ(sce<"sceKernelWaitEventFlag">(g_flag, uint64_t(1), 1, kNull, kNull), kernel_error(kEPERM));
    CHECK_EQ(sce<"sceKernelSetEventFlag">(g_flag, uint64_t(1)), 0);
    result_of(t);
    CHECK_EQ(sce<"sceKernelDeleteEventFlag">(g_flag), 0);
}

// Four that make and four that take, a hundred each; half of those that take give up all the time and try again. Nothing is lost and nothing comes twice.
TEST_CASE(makers_and_takers) {
    static const uint64_t work = guest::function<[](X64Context& c) {
        const uint32_t me = uint32_t(c.r[RDI]);
        meet();
        for (uint32_t i = 0; i < 100; ++i) {
            if (me >= 4) {
                if (g_kind == kSemaphore) CHECK_EQ(sce<"sceKernelSignalSema">(g_sema, 1), 0);
                else CHECK_EQ(sce<"scePthreadSemPost">(&g_sem), 0);
                if (i % 16 == 0) std::this_thread::yield();
                continue;
            }
            for (;;) {
                uint32_t time = i * 7 % 50;
                const int32_t error = g_kind == kSemaphore ? sce<"sceKernelWaitSema">(g_sema, 1, me & 1 ? &time : nullptr)
                                    : me & 1 ? sce<"scePthreadSemTimedwait">(&g_sem, time) : sce<"scePthreadSemWait">(&g_sem);
                CHECK(error == 0 || ((me & 1) && error == kLate));
                if (!error) break;
            }
            ++g_successes;
        }
        ++g_done;
    }>();
    for (const uint32_t attribute : {1u, 2u, 0u}) {
        g_kind = attribute ? kSemaphore : kPosixSemaphore;
        CHECK_EQ(attribute ? new_sema(attribute, 0, 400) : sce<"scePthreadSemInit">(&g_sem, 0, 0u, "units"), 0);
        g_successes = 0;
        together(work);
        CHECK_EQ(uint32_t(g_successes), 400u);
        CHECK_EQ(attribute ? sce<"sceKernelPollSema">(g_sema, 1) : sce<"scePthreadSemTrywait">(&g_sem), attribute ? kBusy : kernel_error(kEAGAIN));
        CHECK_EQ(attribute ? sce<"sceKernelDeleteSema">(g_sema) : sce<"scePthreadSemDestroy">(&g_sem), 0);
    }
}

// ------------------------------------------------------------------------------------------------ POSIX semaphores
TEST_CASE(posix_rules) {
    int32_t units = -1;
    g_sem = 0;
    CHECK(error_of<"sem_wait">(&g_sem) == kEINVAL && error_of<"sem_post">(&g_sem) == kEINVAL && error_of<"sem_destroy">(&g_sem) == kEINVAL);
    CHECK(error_of<"sem_init">(&g_sem, 0, 0x80000000u) == kEINVAL && error_of<"sem_init">(kNull, 0, 1u) == kEINVAL);
    CHECK(error_of<"sem_init">(&g_sem, 0, 2u) == 0 && error_of<"sem_getvalue">(&g_sem, &units) == 0 && units == 2);
    CHECK(error_of<"sem_trywait">(&g_sem) == 0 && error_of<"sem_wait">(&g_sem) == 0 && error_of<"sem_trywait">(&g_sem) == kEAGAIN);
    // a moment that is none matters only if there is nothing to take
    const Timespec wrong{0, 1'000'000'000}, past{1, 0}, later = moment(1500);
    const uint64_t before = now_us();
    CHECK(error_of<"sem_timedwait">(&g_sem, &wrong) == kEINVAL && error_of<"sem_timedwait">(&g_sem, &past) == kETIMEDOUT);
    CHECK_EQ(error_of<"sem_reltimedwait_np">(&g_sem, 1500u), kETIMEDOUT);
    CHECK(now_us() - before >= 1500 && error_of<"sem_timedwait">(&g_sem, &later) == kETIMEDOUT);
    CHECK(error_of<"sem_post">(&g_sem) == 0 && error_of<"sem_timedwait">(&g_sem, &wrong) == 0);
    CHECK_EQ(error_of<"sem_destroy">(&g_sem), 0);
    CHECK(g_sem == 0 && error_of<"sem_trywait">(&g_sem) == kEINVAL);
    CHECK(error_of<"sem_init">(&g_sem, 0, 0x7FFFFFFFu) == 0 && error_of<"sem_post">(&g_sem) == kEOVERFLOW && error_of<"sem_destroy">(&g_sem) == 0);
    // the other names, with the kernel's errors
    CHECK(sce<"scePthreadSemInit">(&g_sem, 1, 0u, "units") == kBad && sce<"scePthreadSemInit">(&g_sem, 0, 1u, "units") == 0);
    CHECK(sce<"scePthreadSemGetvalue">(&g_sem, &units) == 0 && units == 1 && sce<"scePthreadSemWait">(&g_sem) == 0);
    CHECK(sce<"scePthreadSemTimedwait">(&g_sem, 300u) == kLate && sce<"scePthreadSemPost">(&g_sem) == 0 && sce<"scePthreadSemTrywait">(&g_sem) == 0);
    CHECK(sce<"scePthreadSemDestroy">(&g_sem) == 0 && sce<"scePthreadSemPost">(&g_sem) == kBad);
}

TEST_CASE(posix_cancellation) {
    CHECK_EQ(posix<"sem_init">(&g_sem, 0, 0u), 0);
    forget_notes();
    static const uint64_t waits = guest::function<[](X64Context&) { posix<"sem_wait">(&g_sem); note(1); }>();
    uint64_t t = start(waits);
    CHECK(soon([t] { return asleep(t); }));
    CHECK(posix<"pthread_cancel">(t) == 0 && result_of(t) == 1);                       // PTHREAD_CANCELED, and it never came back from the wait
    CHECK_EQ(posix<"sem_post">(&g_sem), 0);                                            // and it is not in the queue any more, to take what comes after it
    CHECK(noted({}) && posix<"sem_trywait">(&g_sem) == 0);
    t = start(waits);
    CHECK(soon([t] { return asleep(t); }) && posix<"sem_post">(&g_sem) == 0);
    result_of(t);
    CHECK(noted({1}) && posix<"sem_destroy">(&g_sem) == 0);
}

TEST_CASE(named) {
    const auto open = [](const char* name, int32_t flags, uint32_t units) {
        services().set_errno(0);
        return posix<"sem_open", uint64_t>(name, flags, 0600, units);
    };
    CHECK(!open("/turns", 0, 0) && services().get_errno() == kENOENT);
    CHECK(!open("turns", 0x200, 0) && services().get_errno() == kEINVAL);
    CHECK(!open("/turns", 0x200, 0x80000000u) && services().get_errno() == kEINVAL);
    const uint64_t first = open("/turns", 0x200, 1), second = open("/turns", 0x200, 7);
    CHECK(first && first == second && !open("/turns", 0xA00, 0) && services().get_errno() == kEEXIST);
    int32_t units = 0;
    CHECK(posix<"sem_getvalue">(first, &units) == 0 && units == 1);                    // the second one's number does not matter
    CHECK_EQ(error_of<"sem_destroy">(first), kEINVAL);
    CHECK(error_of<"sem_close">(first) == 0 && error_of<"sem_wait">(second) == 0);
    CHECK(error_of<"sem_close">(second) == 0 && error_of<"sem_close">(second) == kEINVAL);
    const uint64_t again = open("/turns", 0, 0);                                       // closed by all, and still there
    CHECK(again && error_of<"sem_trywait">(again) == kEAGAIN);
    CHECK(error_of<"sem_unlink">("/turns") == 0 && error_of<"sem_unlink">("/turns") == kENOENT && !open("/turns", 0, 0));
    CHECK(error_of<"sem_post">(again) == 0 && error_of<"sem_trywait">(again) == 0);    // it lives on for whoever has it
    const uint64_t other = open("/turns", 0xA00, 5);
    CHECK(other && other != again && error_of<"sem_close">(again) == 0);
    CHECK(error_of<"sem_close">(other) == 0 && error_of<"sem_unlink">("/turns") == 0);
}

// ------------------------------------------------------------------------------------------------ _umtx_op, the way FreeBSD's libthr uses it
enum {
    kLock, kUnlock, kWait, kWake, kMutexTry, kMutexLock, kMutexUnlock, kCeiling, kCvWait, kCvSignal, kCvBroadcast, kWaitInt, kReadLock, kWriteLock, kRwUnlock,
    kMutexWait = 17, kMutexWake, kSemWait, kSemWake, kWakeMany,
};
static int32_t umtx(void* object, int32_t operation, uint64_t value = 0, const void* first = nullptr, const void* second = nullptr) {
    return error_of<"_umtx_op">(object, operation, value, first, second);
}
static uint32_t my_number() { return uint32_t(sce<"scePthreadGetthreadid">()); }
static std::atomic<uint32_t>& at(uint32_t& word) { return reinterpret_cast<std::atomic<uint32_t>&>(word); }

static uint32_t g_umutex[8], g_ucond[4], g_urwlock[8], g_usem[3];
static uint64_t g_word = 0, g_counter = 0, g_shadow = 0;                               // the last two are plain numbers: only the locks keep them right

static void lock_mutex() {
    uint32_t free = 0;
    if (!at(g_umutex[0]).compare_exchange_strong(free, my_number())) CHECK_EQ(umtx(g_umutex, kMutexLock), 0);
}
static void unlock_mutex() {
    uint32_t mine = my_number();
    if (!at(g_umutex[0]).compare_exchange_strong(mine, 0)) CHECK_EQ(umtx(g_umutex, kMutexUnlock), 0);
}

TEST_CASE(umtx_rules) {
    const Timespec little{0, 1'500'000}, wrong{0, -1};
    g_word = 0x1'0000'0005;
    CHECK(umtx(&g_word, 22) == kEINVAL && umtx(&g_word, -1) == kEINVAL && umtx(nullptr, kWait) == kEFAULT);
    CHECK(umtx(&g_word, kWait, 5) == 0 && umtx(&g_word, kWaitInt, 6) == 0);            // it is another number already
    const uint64_t before = now_us();
    CHECK(umtx(&g_word, kWait, g_word, nullptr, &little) == kETIMEDOUT && umtx(&g_word, kWaitInt, 5, nullptr, &little) == kETIMEDOUT);
    CHECK(now_us() - before >= 3000 && umtx(&g_word, kWait, g_word, nullptr, &wrong) == kEINVAL);
    // a mutex: only its owner lets it go
    std::memset(g_umutex, 0, sizeof g_umutex);
    CHECK_EQ(umtx(g_umutex, kMutexUnlock), kEPERM);
    CHECK(umtx(g_umutex, kMutexTry) == 0 && g_umutex[0] == my_number() && umtx(g_umutex, kMutexTry) == kEBUSY);
    CHECK(umtx(g_umutex, kMutexLock, 0, nullptr, &little) == kETIMEDOUT && g_umutex[0] == (my_number() | 0x80000000u));
    g_umutex[1] = 2;
    CHECK(umtx(g_umutex, kMutexLock) == kEDEADLK && umtx(g_umutex, kMutexUnlock) == 0 && g_umutex[0] == 0 && umtx(g_umutex, kMutexWait) == 0);
    // one that is protected by priority is always marked, and has a ceiling
    uint32_t old = 0;
    CHECK_EQ(umtx(g_umutex, kCeiling, 300, &old), kEINVAL);
    std::memset(g_umutex, 0, sizeof g_umutex);
    g_umutex[0] = 0x80000000u; g_umutex[1] = 8; g_umutex[2] = 256;
    CHECK(umtx(g_umutex, kCeiling, 300, &old) == 0 && old == 256 && g_umutex[2] == 300);
    CHECK(umtx(g_umutex, kMutexLock) == 0 && umtx(g_umutex, kMutexUnlock) == 0 && g_umutex[0] == 0x80000000u);
    // the oldest kind, with a number of the title's choice
    g_word = 0;
    CHECK(umtx(&g_word, kLock, 77) == 0 && g_word == 77 && umtx(&g_word, kUnlock, 78) == kEPERM && umtx(&g_word, kUnlock, 77) == 0 && g_word == 0);
    // reader-writer lock
    std::memset(g_urwlock, 0, sizeof g_urwlock);
    CHECK(umtx(g_urwlock, kRwUnlock) == kEPERM && umtx(g_urwlock, kReadLock) == 0 && umtx(g_urwlock, kReadLock) == 0 && g_urwlock[0] == 2);
    CHECK(umtx(g_urwlock, kWriteLock, 0, nullptr, &little) == kETIMEDOUT && g_urwlock[0] == 2 && g_urwlock[3] == 0);
    CHECK(umtx(g_urwlock, kRwUnlock) == 0 && umtx(g_urwlock, kRwUnlock) == 0 && umtx(g_urwlock, kWriteLock) == 0 && g_urwlock[0] == 0x80000000u);
    CHECK(umtx(g_urwlock, kReadLock, 0, nullptr, &little) == kETIMEDOUT && umtx(g_urwlock, kRwUnlock) == 0 && g_urwlock[0] == 0 && g_urwlock[2] == 0);
    // condition and semaphore, with nobody there
    std::memset(g_umutex, 0, sizeof g_umutex);
    std::memset(g_ucond, 0, sizeof g_ucond);
    std::memset(g_usem, 0, sizeof g_usem);
    CHECK_EQ(umtx(g_ucond, kCvWait, 0, g_umutex, &little), kEPERM);
    lock_mutex();
    CHECK(umtx(g_ucond, kCvWait, 0, g_umutex, &little) == kETIMEDOUT && g_umutex[0] == 0 && g_ucond[0] == 0);
    lock_mutex();
    const Timespec later = moment(1500);
    CHECK(umtx(g_ucond, kCvWait, 2, g_umutex, &later) == kETIMEDOUT && umtx(g_ucond, kCvSignal) == 0);
    CHECK(umtx(g_usem, kSemWait, 0, nullptr, &little) == kETIMEDOUT && g_usem[0] == 1);
    g_usem[1] = 1;
    CHECK(umtx(g_usem, kSemWait) == 0 && umtx(g_usem, kSemWake) == 0 && g_usem[0] == 0);
}

TEST_CASE(umtx_wakes) {
    static const uint64_t waits = guest::function<[](X64Context& c) {
        const int me = int(c.r[RDI]);
        CHECK_EQ(me < 3 ? umtx(&g_word, kWait, 9) : umtx(g_usem, kWaitInt, 9), 0);
        note(me);
    }>();
    g_word = 9;
    g_usem[0] = 9;
    forget_notes();
    const std::vector<uint64_t> threads = start_waiting(waits, 5);
    CHECK(umtx(&g_word, kWake, 1) == 0 && noted({0}));                                 // the first one of that address
    void* const words[2] = {&g_word, g_usem};
    CHECK(asleep(threads[1]) && asleep(threads[3]) && umtx(const_cast<void**>(words), kWakeMany, 2) == 0 && noted_so_many(5));
    join_all(threads);
}

TEST_CASE(umtx_with_eight) {
    std::memset(g_umutex, 0, sizeof g_umutex);
    std::memset(g_ucond, 0, sizeof g_ucond);
    std::memset(g_urwlock, 0, sizeof g_urwlock);
    std::memset(g_usem, 0, sizeof g_usem);
    g_counter = g_shadow = 0;
    g_successes = 0;
    static int filled;                                                                 // of a buffer with four places, under the mutex
    static uint64_t left, right;                                                       // under the reader-writer lock
    filled = 0;
    left = right = 0;
    together(guest::function<[](X64Context& c) {
        const bool makes = c.r[RDI] & 1;
        meet();
        for (int i = 0; i < 50; ++i) {
            lock_mutex();
            while (makes ? filled == 4 : filled == 0) {
                const Timespec little{0, int64_t(i) * 1000};
                const int32_t error = umtx(g_ucond, kCvWait, 0, g_umutex, i % 3 ? nullptr : &little);
                CHECK(error == 0 || error == kETIMEDOUT);
                lock_mutex();
            }
            filled += makes ? 1 : -1;
            ++g_counter;
            CHECK_EQ(umtx(g_ucond, kCvBroadcast), 0);
            unlock_mutex();

            CHECK_EQ(umtx(g_urwlock, makes ? kWriteLock : kReadLock), 0);
            if (makes) { ++left; ++right; } else CHECK(left == right);
            CHECK_EQ(umtx(g_urwlock, kRwUnlock), 0);

            if (makes) {
                ++at(g_usem[1]);
                if (at(g_usem[0])) CHECK_EQ(umtx(g_usem, kSemWake), 0);
            } else {
                for (;;) {
                    uint32_t n = at(g_usem[1]);
                    while (n && !at(g_usem[1]).compare_exchange_weak(n, n - 1)) {}
                    if (n) break;
                    CHECK_EQ(umtx(g_usem, kSemWait), 0);
                }
                ++g_successes;
            }
        }
        ++g_done;
    }>());
    CHECK(g_counter == 400 && filled == 0 && left == 200 && right == 200 && g_successes == 200 && g_usem[1] == 0);
    CHECK((g_umutex[0] & 0x7FFFFFFFu) == 0 && g_urwlock[0] == 0);
}

static void everything() {
    sema_rules(); who_is_first(); sema_units(); timeouts(); cancelled_and_deleted(); flag_rules(); flag_waiters(); makers_and_takers(); posix_rules();
    posix_cancellation(); named(); umtx_rules(); umtx_wakes(); umtx_with_eight();
}

TEST_MAIN_BEGIN
    add_system();
    RUN(sema_rules); RUN(who_is_first); RUN(sema_units); RUN(timeouts); RUN(cancelled_and_deleted); RUN(flag_rules); RUN(flag_waiters); RUN(makers_and_takers);
    RUN(posix_rules); RUN(posix_cancellation); RUN(named); RUN(umtx_rules); RUN(umtx_wakes); RUN(umtx_with_eight);
    using namespace std::chrono;
    const auto begun = steady_clock::now();
    const auto took = [&] { return (long long)duration_cast<milliseconds>(steady_clock::now() - begun).count(); };
    int rounds = 1;
    while (rounds < 100 && took() < 20'000 && !nue_test::failures()) { everything(); ++rounds; }
    std::printf("  %d rounds, %lld ms\n", rounds, took());
TEST_MAIN_END
