// The title's threads: creation, results, detaching, stacks, attributes, keys, the order of a thread's end, cancellation, pthread_once, priorities, suspension, what
// interrupts a wait, threads of the host, and a title whose main thread leaves first. Functions are called as a title calls them: by NID, through the tables. Everything but the
// title runs a hundred times in one process: what goes wrong between threads seldom does so the first time.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "threads/pthread.hpp"
#include "threads/thread_atexit.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace nue::legacy::ps4;
namespace sys = nue::legacy::ps4::system;
namespace x64 = nue::legacy::x64;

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

// With a comma between their angle brackets, and so no text for a macro.
static uint64_t own_handle() { return sce<"scePthreadSelf", uint64_t>(); }
static uint64_t sce_value_of(int32_t key) { return sce<"scePthreadGetspecific", uint64_t>(key); }
static uint64_t value_of(int32_t key) { return posix<"pthread_getspecific", uint64_t>(key); }

static constexpr uint64_t kNull = 0, kCanceled = 1;
struct Timespec { int64_t s, ns; };

static uint64_t start(uint64_t entry, uint64_t argument = 0, const uint64_t* attr = nullptr, const char* name = "worker") {
    uint64_t thread = 0;
    EXPECT_EQ(sce<"scePthreadCreate">(&thread, attr, entry, argument, name), 0);
    return thread;
}
static uint64_t result_of(uint64_t thread) {
    uint64_t result = 0xBAD;
    EXPECT_EQ(sce<"scePthreadJoin">(thread, &result), 0);
    return result;
}
template <class F> static bool soon(F&& come) {              // generous: only a mistake takes this long
    for (int i = 0; i < 200; ++i) { if (come()) return true; std::this_thread::yield(); }
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < until) { if (come()) return true; std::this_thread::sleep_for(std::chrono::microseconds(200)); }
    return false;
}
static void pause_for(int microseconds) { std::this_thread::sleep_for(std::chrono::microseconds(microseconds)); }
static bool asleep(uint64_t thread) {
    sys::Pthread* const t = sys::from_handle(thread);
    if (!t) return false;
    std::lock_guard lock(t->parking);
    return t->asleep;
}

static uint64_t g_variable = 0;
static std::atomic<uint32_t> g_flag{0}, g_count{0};
static std::string g_log;                                     // only one thread writes to it at a time
static std::mutex g_log_lock;
static void note(char what) { std::lock_guard lock(g_log_lock); g_log += what; }
static std::string noted() { std::lock_guard lock(g_log_lock); return std::exchange(g_log, {}); }
static void check_noted(const char* wanted) { const std::string all = noted(); CHECK_STR(all.c_str(), wanted); }

// ------------------------------------------------------------------------------------------------ beginning and end
TEST_CASE(results) {
    g_variable = 0;
    const uint64_t entry = guest::function<[](X64Context& c) {
        const uint64_t argument = c.r[RDI], me = own_handle();
        EXPECT_EQ(me, g_variable);                            // the title's variable has the handle before the thread begins
        const int32_t id = sce<"scePthreadGetthreadid">();
        EXPECT(id > 0 && *reinterpret_cast<const uint64_t*>(me) == uint64_t(id));      // titles read the number through the handle
        EXPECT_EQ(posix<"pthread_getthreadid_np">(), id);
        EXPECT(reinterpret_cast<uint64_t>(current_thread().tcb->thread) == me);
        c.r[RAX] = argument * 2;
    }>();
    std::set<uint32_t> ids;
    for (uint64_t i = 1; i <= 4; ++i) {
        CHECK_EQ(sce<"scePthreadCreate">(&g_variable, kNull, entry, i << 40, kNull), 0);
        ids.insert(*reinterpret_cast<const uint32_t*>(g_variable));
        CHECK(result_of(g_variable) == i << 41);              // all 64 bits
    }
    CHECK_EQ(ids.size(), 4u);
    uint64_t result = 0;
    CHECK_EQ(posix<"pthread_create">(&g_variable, kNull, entry, 21), 0);
    CHECK_EQ(posix<"pthread_join">(g_variable, &result), 0);
    CHECK_EQ(result, 42u);
    CHECK_EQ(posix<"pthread_join">(g_variable, &result), kESRCH);                      // it is nobody's handle any more
    CHECK_EQ(uint32_t(sce<"scePthreadJoin">(g_variable, &result)), 0x80020003u);
    CHECK_EQ(sce<"scePthreadJoin">(kNull, &result), kernel_error(kEINVAL));
    CHECK_EQ(sce<"scePthreadJoin">(&result, &result), kernel_error(kESRCH));
    const uint64_t me = own_handle();
    CHECK_EQ(sce<"scePthreadJoin">(me, &result), kernel_error(kEDEADLK));
    CHECK(sce<"scePthreadEqual">(me, me) == 1 && sce<"scePthreadEqual">(me, g_variable) == 0);
    CHECK_EQ(result, 42u);
}

TEST_CASE(timed_join) {
    g_flag = 0;
    const uint64_t t = start(guest::function<[](X64Context& c) { EXPECT(soon([] { return g_flag == 1; })); c.r[RAX] = 5; }>());
    uint64_t result = 0;
    const Timespec past{0, 0}, wrong{0, 1'000'000'000};
    CHECK_EQ(sce<"scePthreadTimedjoin">(t, &result, &past), kernel_error(kETIMEDOUT));
    CHECK_EQ(posix<"pthread_timedjoin_np">(t, &result, &wrong), kEINVAL);
    CHECK_EQ(posix<"pthread_timedjoin_np">(t, &result, kNull), kEINVAL);
    // two that want the same thread: the second is told so, and the first gets it
    const uint64_t first = start(guest::function<[](X64Context& c) {
        const uint64_t wanted = c.r[RDI];
        uint64_t r = 0;
        int32_t e;
        while ((e = posix<"pthread_join">(wanted, &r)) == kEOPNOTSUPP) std::this_thread::yield();       // while the test has a look
        EXPECT_EQ(e, 0);
        c.r[RAX] = r + 1;
    }>(), t);
    CHECK(soon([&] { return posix<"pthread_timedjoin_np">(t, &result, &past) == kEOPNOTSUPP; }));
    CHECK_EQ(posix<"pthread_detach">(t), kEINVAL);
    g_flag = 1;
    CHECK_EQ(result_of(first), 6u);
}

TEST_CASE(detached) {
    g_flag = 0;
    const uint64_t waits = guest::function<[](X64Context& c) { EXPECT(soon([] { return g_flag == 1; })); c.r[RAX] = 1; }>();
    uint64_t attr = 0;
    int32_t state = -1;
    CHECK_EQ(sce<"scePthreadAttrInit">(&attr), 0);
    CHECK_EQ(sce<"scePthreadAttrSetdetachstate">(&attr, 1), 0);
    CHECK(sce<"scePthreadAttrGetdetachstate">(&attr, &state) == 0 && state == 1);
    CHECK_EQ(sce<"scePthreadAttrSetdetachstate">(&attr, 2), kernel_error(kEINVAL));
    const uint64_t born = start(waits, 0, &attr), later = start(waits), finished = start(guest::function<[](X64Context& c) { c.r[RAX] = 0; }>());
    CHECK_EQ(posix<"pthread_join">(born, kNull), kEINVAL);
    CHECK_EQ(posix<"pthread_detach">(born), kEINVAL);
    CHECK_EQ(posix<"pthread_detach">(later), 0);
    CHECK_EQ(posix<"pthread_detach">(later), kEINVAL);
    CHECK_EQ(posix<"pthread_join">(later, kNull), kEINVAL);
    CHECK(soon([&] { return sys::from_handle(finished)->finished.load(); }));
    CHECK_EQ(posix<"pthread_detach">(finished), 0);           // one that is over goes at once
    CHECK_EQ(posix<"pthread_detach">(finished), kESRCH);
    g_flag = 1;
    CHECK(soon([&] { return posix<"pthread_detach">(born) == kESRCH && posix<"pthread_join">(later, kNull) == kESRCH; }));
    CHECK_EQ(posix<"pthread_detach">(kNull), kEINVAL);
    CHECK_EQ(sce<"scePthreadAttrDestroy">(&attr), 0);
}

// The thread says where its registers point, and what the attributes of a living thread say about its stack.
struct Stack { uint64_t rsp = 0, low = 0, bytes = 0, guard = 0; };
static void stack_probe(X64Context& c) {
    Stack& s = *reinterpret_cast<Stack*>(c.r[RDI]);
    s.rsp = c.r[RSP];
    uint64_t attr = 0;
    EXPECT_EQ(sce<"scePthreadAttrInit">(&attr), 0);
    EXPECT_EQ(sce<"scePthreadAttrGet">(own_handle(), &attr), 0);
    EXPECT_EQ(sce<"scePthreadAttrGetstack">(&attr, &s.low, &s.bytes), 0);
    EXPECT_EQ(sce<"scePthreadAttrGetguardsize">(&attr, &s.guard), 0);
    uint64_t low = 0, bytes = 0;
    EXPECT(sce<"scePthreadAttrGetstackaddr">(&attr, &low) == 0 && low == s.low && sce<"scePthreadAttrGetstacksize">(&attr, &bytes) == 0 && bytes == s.bytes);
    sce<"scePthreadAttrDestroy">(&attr);
    *reinterpret_cast<volatile uint64_t*>(s.low) = 7;         // all of it is there
    c.r[RAX] = 0;
}
TEST_CASE(stacks) {
    const uint64_t entry = guest::function<&stack_probe>();
    Stack s;
    result_of(start(entry, reinterpret_cast<uint64_t>(&s)));
    CHECK(s.bytes == 64 << 10 && s.rsp > s.low && s.rsp <= s.low + s.bytes && s.guard == 16 << 10);
    uint64_t attr = 0;
    CHECK_EQ(posix<"pthread_attr_init">(&attr), 0);
    CHECK_EQ(posix<"pthread_attr_setstacksize">(&attr, uint64_t(16383)), kEINVAL);
    CHECK_EQ(posix<"pthread_attr_setstacksize">(&attr, uint64_t(1) << 20), 0);
    result_of(start(entry, reinterpret_cast<uint64_t>(&s), &attr));
    CHECK(s.bytes == 1 << 20 && s.rsp > s.low && s.rsp <= s.low + s.bytes);
    // memory of the title's own, twice: after the join it is the title's again
    alignas(16) static uint8_t mine[(32 << 10) + 16];
    CHECK_EQ(posix<"pthread_attr_setstack">(&attr, mine, uint64_t(sizeof mine)), 0);
    for (int i = 0; i < 2; ++i) {
        std::fill(std::begin(mine), std::end(mine), uint8_t(0xEE));
        result_of(start(entry, reinterpret_cast<uint64_t>(&s), &attr));
        CHECK(s.low == reinterpret_cast<uint64_t>(mine) && s.bytes == sizeof mine && s.guard == 0 && s.rsp > s.low && s.rsp <= s.low + s.bytes);
        CHECK(mine[0] == 7 && mine[8] == 0xEE && std::any_of(std::end(mine) - 4096, std::end(mine), [](uint8_t b) { return b != 0xEE; }));
    }
    CHECK_EQ(posix<"pthread_attr_destroy">(&attr), 0);
}

TEST_CASE(attributes) {
    uint64_t a = 0;
    int32_t v = -1, w = -1;
    uint64_t n = 0, m = 1;
    CHECK_EQ(posix<"pthread_attr_init">(kNull), kEINVAL);
    CHECK_EQ(posix<"pthread_attr_getstacksize">(&a, &n), kEINVAL);                      // nothing there yet
    CHECK_EQ(posix<"pthread_attr_init">(&a), 0);
    CHECK(posix<"pthread_attr_getstack">(&a, &m, &n) == 0 && m == 0 && n == 64 << 10);
    CHECK(posix<"pthread_attr_getguardsize">(&a, &n) == 0 && n == 16 << 10);
    CHECK(posix<"pthread_attr_getdetachstate">(&a, &v) == 0 && v == 0);
    CHECK(posix<"pthread_attr_getinheritsched">(&a, &v) == 0 && v == 4);
    CHECK(posix<"pthread_attr_getschedpolicy">(&a, &v) == 0 && v == 1 && posix<"pthread_attr_getschedparam">(&a, &w) == 0 && w == 700);
    CHECK(posix<"pthread_attr_getscope">(&a, &v) == 0 && v == 2);
    CHECK(sce<"scePthreadAttrGetaffinity">(&a, &n) == 0 && n == ~uint64_t(0));
    v = 255;
    CHECK_EQ(posix<"pthread_attr_setschedparam">(&a, &v), kEOPNOTSUPP);
    v = 767;
    CHECK_EQ(posix<"pthread_attr_setschedparam">(&a, &v), 0);
    CHECK_EQ(posix<"pthread_attr_setschedpolicy">(&a, 4), kEOPNOTSUPP);
    CHECK(posix<"pthread_attr_setschedpolicy">(&a, 2) == 0 && posix<"pthread_attr_getschedparam">(&a, &w) == 0 && w == 900);
    CHECK_EQ(sce<"scePthreadAttrSetinheritsched">(&a, 1), kernel_error(kEOPNOTSUPP));
    CHECK(sce<"scePthreadAttrSetinheritsched">(&a, 0) == 0 && sce<"scePthreadAttrGetinheritsched">(&a, &v) == 0 && v == 0);
    CHECK(sce<"scePthreadAttrSetscope">(&a, 0) == 0 && sce<"scePthreadAttrSetscope">(&a, 1) == kernel_error(kEINVAL));
    CHECK(sce<"scePthreadAttrSetaffinity">(&a, uint64_t(0x15)) == 0);
    uint64_t set[2] = {9, 9};
    CHECK(posix<"pthread_attr_getaffinity_np">(&a, uint64_t(16), set) == 0 && set[0] == 0x15 && set[1] == 0);
    CHECK_EQ(posix<"pthread_attr_destroy">(&a), 0);
    CHECK_EQ(a, 0u);
    CHECK_EQ(posix<"pthread_attr_destroy">(&a), kEINVAL);
    CHECK_EQ(posix<"pthread_create">(&n, &a, uint64_t(1), 0), kEINVAL);                  // attributes that are gone
}

// ------------------------------------------------------------------------------------------------ what a thread does last
static int32_t g_first_key = -1, g_second_key = -1;
TEST_CASE(order_of_the_end) {
    noted();
    const uint64_t first = guest::function<[](X64Context& c) {
        note(char('0' + c.r[RDI]));
        EXPECT_EQ(sce_value_of(g_first_key), kNull);         // its value is gone when the destructor runs
    }>();
    const uint64_t second = guest::function<[](X64Context& c) { note(char('0' + c.r[RDI])); }>();
    static const uint64_t handler = guest::function<[](X64Context& c) { note(char(c.r[RDI])); }>();
    CHECK(sce<"scePthreadKeyCreate">(&g_first_key, first) == 0 && sce<"scePthreadKeyCreate">(&g_second_key, second) == 0 && g_first_key < g_second_key);
    sce<"_sceKernelSetThreadDtors", void>(guest::function<[](X64Context&) { note('T'); }>());

    static const uint64_t deep = guest::function<[](X64Context&) {
        posix<"pthread_cleanup_push", void>(handler, int64_t('c'));
        sce<"scePthreadExit", void>(uint64_t(77));
        note('!');
    }>();
    const uint64_t exits = guest::function<[](X64Context& c) {
        sce<"scePthreadSetspecific">(g_second_key, uint64_t(2));
        sce<"scePthreadSetspecific">(g_first_key, uint64_t(1));
        posix<"pthread_cleanup_push", void>(handler, int64_t('a'));
        uint64_t info[8] = {};
        sce<"__pthread_cleanup_push_imp", void>(handler, int64_t('b'), info);
        guest::call(c, deep);
        note('!');
    }>();
    CHECK_EQ(result_of(start(exits)), 77u);
    check_noted("cbaT12");

    const uint64_t returns = guest::function<[](X64Context& c) {
        posix<"pthread_cleanup_push", void>(handler, int64_t('a'));
        posix<"pthread_cleanup_push", void>(handler, int64_t('b'));
        posix<"pthread_cleanup_push", void>(handler, int64_t('c'));
        posix<"pthread_cleanup_pop", void>(1);
        posix<"pthread_cleanup_pop", void>(0);
        note('-');
        c.r[RAX] = 78;
    }>();
    CHECK_EQ(result_of(start(returns)), 78u);
    check_noted("c-aT");
    sce<"_sceKernelSetThreadDtors", void>(kNull);
    CHECK(sce<"scePthreadKeyDelete">(g_first_key) == 0 && sce<"scePthreadKeyDelete">(g_second_key) == 0);
}

TEST_CASE(keys) {
    // a destructor that sets its value again is called four times and no more
    g_count = 0;
    const uint64_t stubborn = guest::function<[](X64Context& c) {
        const uint64_t v = c.r[RDI];
        ++g_count;
        sce<"scePthreadSetspecific">(g_first_key, v + 1);
        EXPECT_EQ(v, g_count.load());
    }>();
    const uint64_t never = guest::function<[](X64Context&) { note('!'); }>();
    CHECK(posix<"pthread_key_create">(&g_first_key, stubborn) == 0 && posix<"pthread_key_create">(&g_second_key, never) == 0);
    const uint64_t uses = guest::function<[](X64Context& c) {
        EXPECT(value_of(g_first_key) == 0);
        EXPECT(posix<"pthread_setspecific">(g_first_key, uint64_t(1)) == 0 && posix<"pthread_setspecific">(g_second_key, uint64_t(9)) == 0);
        g_flag = 1;
        EXPECT(soon([] { return g_flag == 2; }));
        // the test has deleted the second key and made one with the same number: this thread has no value for that one
        EXPECT_EQ(value_of(g_second_key), kNull);
        c.r[RAX] = value_of(g_first_key);
    }>();
    g_flag = 0;
    CHECK_EQ(posix<"pthread_setspecific">(g_second_key, uint64_t(4)), 0);
    const uint64_t t = start(uses);
    CHECK(soon([] { return g_flag == 1; }));
    int32_t again = -1;
    CHECK_EQ(value_of(g_second_key), 4u);                 // each thread has its own
    CHECK_EQ(posix<"pthread_key_delete">(g_second_key), 0);
    CHECK_EQ(value_of(g_second_key), 0u);
    CHECK_EQ(posix<"pthread_setspecific">(g_second_key, uint64_t(4)), kEINVAL);
    CHECK_EQ(posix<"pthread_key_delete">(g_second_key), kEINVAL);
    CHECK(posix<"pthread_key_create">(&again, never) == 0 && again == g_second_key);
    g_flag = 2;
    CHECK_EQ(result_of(t), 1u);
    CHECK_EQ(g_count.load(), 4u);
    check_noted("");
    CHECK(posix<"pthread_key_delete">(g_first_key) == 0 && posix<"pthread_key_delete">(again) == 0);

    std::vector<int32_t> all;
    int32_t key = -1, error = 0;
    while ((error = sce<"scePthreadKeyCreate">(&key, kNull)) == 0 && all.size() < 300) all.push_back(key);
    CHECK_EQ(all.size(), 256u);
    CHECK_EQ(error, kernel_error(kEAGAIN));
    for (const int32_t k : all) CHECK_EQ(sce<"scePthreadKeyDelete">(k), 0);
    CHECK(sce<"scePthreadKeyDelete">(256) == kernel_error(kEINVAL) && sce<"scePthreadKeyDelete">(-1) == kernel_error(kEINVAL));
}

// ------------------------------------------------------------------------------------------------ cancellation
static uint64_t g_mutex = 0, g_cond = 0, g_target = 0;
TEST_CASE(cancellation) {
    noted();
    g_flag = 0;
    // in a condition's wait: the cleanup handler finds the mutex locked
    CHECK(sce<"scePthreadMutexInit">(&g_mutex, kNull, "mutex") == 0 && sce<"scePthreadCondInit">(&g_cond, kNull, "cond") == 0);
    static const uint64_t unlock = guest::function<[](X64Context&) {
        EXPECT_EQ(sce<"scePthreadMutexIsowned">(&g_mutex), 1);
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        note('u');
    }>();
    const uint64_t waits = guest::function<[](X64Context&) {
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        posix<"pthread_cleanup_push", void>(unlock, 0);
        sce<"scePthreadCondWait">(&g_cond, &g_mutex);
        note('!');
    }>();
    uint64_t t = start(waits);
    CHECK(soon([&] { return asleep(t); }));
    CHECK_EQ(sce<"scePthreadCancel">(t), 0);
    CHECK_EQ(result_of(t), kCanceled);
    check_noted("u");
    CHECK(sce<"scePthreadMutexTrylock">(&g_mutex) == 0 && sce<"scePthreadMutexUnlock">(&g_mutex) == 0);
    // before it waits
    t = start(guest::function<[](X64Context&) { EXPECT(soon([] { return g_flag == 9; })); sce<"scePthreadTestcancel", void>(); note('!'); }>());
    CHECK_EQ(sce<"scePthreadCancel">(t), 0);
    g_flag = 9;
    CHECK_EQ(result_of(t), kCanceled);

    // a thread that has forbidden it goes on until it allows it
    g_flag = 0;
    t = start(guest::function<[](X64Context&) {
        int32_t old = -1;
        EXPECT(posix<"pthread_setcancelstate">(1, &old) == 0 && old == 0);
        g_flag = 1;
        EXPECT(soon([] { return g_flag == 2; }));
        posix<"pthread_testcancel", void>();
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        EXPECT_EQ(sce<"scePthreadCondTimedwait">(&g_cond, &g_mutex, 200), kernel_error(kETIMEDOUT));
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        note('a');
        EXPECT(posix<"pthread_setcancelstate">(0, &old) == 0 && old == 1);
        note('b');                                            // allowing it is no cancellation point
        posix<"pthread_testcancel", void>();
        note('!');
    }>());
    CHECK(soon([] { return g_flag == 1; }));
    CHECK_EQ(posix<"pthread_cancel">(t), 0);
    g_flag = 2;
    CHECK_EQ(result_of(t), kCanceled);
    check_noted("ab");

    // joining is a cancellation point, and the thread that was to be joined stays to be joined
    g_flag = 0;
    g_target = start(guest::function<[](X64Context& c) { EXPECT(soon([] { return g_flag == 1; })); c.r[RAX] = 3; }>());
    t = start(guest::function<[](X64Context&) { uint64_t r = 0; sce<"scePthreadJoin">(g_target, &r); note('!'); }>());
    CHECK(soon([&] { return asleep(t); }));
    CHECK_EQ(sce<"scePthreadCancel">(t), 0);
    CHECK_EQ(result_of(t), kCanceled);
    g_flag = 1;
    CHECK_EQ(result_of(g_target), 3u);

    // at any call of the system, if the thread wants that
    t = start(guest::function<[](X64Context&) {
        int32_t old = -1;
        EXPECT(sce<"scePthreadSetcanceltype">(2, &old) == 0 && old == 0);
        for (;;) sce<"scePthreadYield", void>();
    }>());
    CHECK_EQ(sce<"scePthreadCancel">(t), 0);
    CHECK_EQ(result_of(t), kCanceled);
    CHECK_EQ(sce<"scePthreadCancel">(t), kernel_error(kESRCH));
    CHECK(posix<"pthread_setcancelstate">(2, kNull) == kEINVAL && posix<"pthread_setcanceltype">(1, kNull) == kEINVAL);
    check_noted("");
    CHECK(sce<"scePthreadCondDestroy">(&g_cond) == 0 && sce<"scePthreadMutexDestroy">(&g_mutex) == 0);
}

TEST_CASE(exit_with_a_lock) {
    g_mutex = 0;
    const uint64_t leaves = guest::function<[](X64Context&) { EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0); sce<"scePthreadExit", void>(uint64_t(4)); }>();
    CHECK_EQ(result_of(start(leaves)), 4u);
    CHECK_EQ(sce<"scePthreadMutexTrylock">(&g_mutex), kernel_error(kEBUSY));             // a mutex does not go with its owner
    CHECK_EQ(sce<"scePthreadMutexTimedlock">(&g_mutex, 500), kernel_error(kETIMEDOUT));
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), kernel_error(kEPERM));
    CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), kernel_error(kEBUSY));
    g_mutex = 0;
}

// ------------------------------------------------------------------------------------------------ once
struct alignas(8) Once { int32_t state; int32_t unused; uint64_t mutex; };
static Once g_once{};
TEST_CASE(once) {
    static const uint64_t slow = guest::function<[](X64Context&) { ++g_count; pause_for(300); g_variable = 0x600D; }>();
    const uint64_t racer = guest::function<[](X64Context& c) {
        ++g_flag;
        EXPECT(soon([] { return g_flag >= 8; }));
        EXPECT_EQ(sce<"scePthreadOnce">(&g_once, slow), 0);
        c.r[RAX] = g_variable;
    }>();
    g_once = {};
    g_count = g_flag = 0;
    g_variable = 0;
    uint64_t threads[8];
    for (uint64_t& t : threads) t = start(racer);
    for (const uint64_t t : threads) CHECK_EQ(result_of(t), 0x600Du);
    CHECK_EQ(g_count.load(), 1u);
    CHECK_EQ(posix<"pthread_once">(&g_once, slow), 0);
    CHECK_EQ(g_count.load(), 1u);
    g_once.state = 7;
    CHECK(posix<"pthread_once">(&g_once, slow) == kEINVAL && posix<"pthread_once">(kNull, slow) == kEINVAL && posix<"pthread_once">(&g_once, kNull) == kEINVAL);
    // the thread ends inside the function, while another one waits for it: that one runs it again
    g_once = {};
    g_count = 0;
    static const uint64_t fails = guest::function<[](X64Context&) {
        if (++g_count > 1) return;
        EXPECT(soon([] { return reinterpret_cast<std::atomic<int32_t>*>(&g_once.state)->load() == 3; }));
        sce<"scePthreadExit", void>(uint64_t(1));
    }>();
    const uint64_t calls = guest::function<[](X64Context& c) { EXPECT_EQ(sce<"scePthreadOnce">(&g_once, fails), 0); c.r[RAX] = 2; }>();
    const uint64_t a = start(calls), b = start(calls);
    CHECK_EQ(result_of(a) + result_of(b), 3u);
    CHECK(g_count == 2 && g_once.state == 1);
}

// ------------------------------------------------------------------------------------------------ priorities, cores, names
TEST_CASE(scheduling) {
    g_flag = 0;
    const uint64_t me = own_handle(), waits = guest::function<[](X64Context& c) { EXPECT(soon([] { return g_flag == 1; })); c.r[RAX] = 0; }>();
    uint64_t attr = 0, mask = 0;
    int32_t priority = 300, policy = 0, mine = 0;
    sce<"scePthreadAttrInit">(&attr);
    CHECK_EQ(sce<"scePthreadAttrSetschedparam">(&attr, &priority), 0);
    CHECK_EQ(sce<"scePthreadAttrSetaffinity">(&attr, uint64_t(3)), 0);
    CHECK_EQ(sce<"scePthreadGetprio">(me, &mine), 0);
    const uint64_t inherits = start(waits, 0, &attr);
    CHECK_EQ(sce<"scePthreadAttrSetinheritsched">(&attr, 0), 0);
    const uint64_t own = start(waits, 0, &attr);
    CHECK(sce<"scePthreadGetprio">(inherits, &priority) == 0 && priority == mine);      // what the attributes say counts only for those that do not inherit
    CHECK(sce<"scePthreadGetprio">(own, &priority) == 0 && priority == 300);
    CHECK(sce<"scePthreadSetprio">(own, 767) == 0 && sce<"scePthreadGetprio">(own, &priority) == 0 && priority == 767);
    CHECK(sce<"scePthreadSetprio">(own, 768) == kernel_error(kEINVAL) && sce<"scePthreadSetprio">(own, 255) == kernel_error(kEINVAL));
    CHECK(sce<"scePthreadSetprio">(kNull, 700) == kernel_error(kEINVAL) && sce<"scePthreadSetprio">(&attr, 700) == kernel_error(kESRCH));
    priority = 500;
    CHECK_EQ(posix<"pthread_setschedparam">(own, 3, &priority), 0);
    priority = 0;
    CHECK(posix<"pthread_getschedparam">(own, &policy, &priority) == 0 && policy == 3 && priority == 500);
    CHECK_EQ(posix<"pthread_setschedparam">(own, 4, &priority), kEINVAL);
    CHECK(posix<"sched_get_priority_max">(1) == 767 && posix<"sched_get_priority_min">(3) == 256);

    CHECK(sce<"scePthreadGetaffinity">(own, &mask) == 0 && mask == 3);
    const uint64_t set[2] = {0x18, 0}, none[2] = {uint64_t(1) << 40, 0};
    CHECK_EQ(posix<"pthread_setaffinity_np">(own, uint64_t(sizeof set), set), 0);
    CHECK(sce<"scePthreadGetaffinity">(own, &mask) == 0 && mask == 0x18);
    CHECK_EQ(posix<"pthread_setaffinity_np">(own, uint64_t(sizeof none), none), kEINVAL);

    char name[32];
    CHECK(sce<"scePthreadGetname">(own, name) == 0);
    CHECK_STR(name, "worker");
    CHECK_EQ(sce<"scePthreadRename">(own, "a name with more letters than there is room for"), 0);
    CHECK(posix<"pthread_getname_np">(own, name) == 0);
    CHECK_STR(name, "a name with more letters than t");
    CHECK_EQ(posix<"pthread_rename_np">(&attr, "x"), kESRCH);
    g_flag = 1;
    result_of(inherits);
    result_of(own);
    sce<"scePthreadAttrDestroy">(&attr);
}

// ------------------------------------------------------------------------------------------------ stopping, and coming back from a wait
TEST_CASE(suspension) {
    g_flag = g_count = 0;
    uint64_t attr = 0;
    sce<"scePthreadAttrInit">(&attr);
    CHECK_EQ(sce<"scePthreadAttrSetcreatesuspend">(&attr), 0);
    const uint64_t t = start(guest::function<[](X64Context& c) { while (g_flag == 0) { ++g_count; sce<"scePthreadYield", void>(); } c.r[RAX] = 6; }>(), 0, &attr);
    pause_for(2000);
    CHECK_EQ(g_count.load(), 0u);                             // it has not begun
    CHECK_EQ(sce<"scePthreadResume">(t), 0);
    CHECK(soon([] { return g_count > 3; }));
    CHECK_EQ(sce<"scePthreadSuspend">(t), 0);
    CHECK(soon([&] { return asleep(t); }));                   // at once, unless the host is too busy to let it get there
    const uint32_t seen = g_count;
    pause_for(2000);
    CHECK_EQ(g_count.load(), seen);
    CHECK_EQ(posix<"pthread_resume_np">(t), 0);
    CHECK(soon([&] { return g_count > seen; }));
    g_flag = 1;
    CHECK_EQ(result_of(t), 6u);
    CHECK_EQ(posix<"pthread_suspend_np">(own_handle()), kEDEADLK);
    CHECK(posix<"pthread_suspend_np">(t) == kESRCH && posix<"pthread_resume_np">(t) == kESRCH);
    sce<"scePthreadAttrDestroy">(&attr);
}

// Threads that wait for each kind of thing here are asked to run a handler. Each does, goes on waiting for what it waited for, and gets it.
static std::atomic<uint64_t> g_signals{0};
static uint64_t g_lock = 0, g_barrier = 0, g_other = 0;
static bool g_ready = false;
TEST_CASE(interruption) {
    g_mutex = g_cond = g_lock = g_other = 0;
    g_ready = false;
    g_signals = 0;
    g_flag = 0;
    sys::set_signal_delivery([](sys::Pthread& t, uint32_t signal) {
        EXPECT(&t == &sys::self() && signal == 30);
        EXPECT(sce<"scePthreadMutexLock">(&g_other) == 0 && sce<"scePthreadMutexUnlock">(&g_other) == 0);       // a handler calls the system too, and may have to wait for it
        ++g_signals;
    });
    CHECK_EQ(sce<"scePthreadBarrierInit">(&g_barrier, kNull, 2, "barrier"), 0);
    g_target = start(guest::function<[](X64Context&) { EXPECT(soon([] { return g_flag == 1; })); }>());
    CHECK(sce<"scePthreadMutexLock">(&g_mutex) == 0 && sce<"scePthreadRwlockWrlock">(&g_lock) == 0);
    static uint64_t second = 0;                               // for the condition: the first mutex is taken
    second = 0;
    const uint64_t threads[] = {
        start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadMutexLock">(&g_mutex) == 0 && sce<"scePthreadMutexUnlock">(&g_mutex) == 0); }>()),
        start(guest::function<[](X64Context&) {
            EXPECT_EQ(sce<"scePthreadMutexLock">(&second), 0);
            while (!g_ready) EXPECT_EQ(sce<"scePthreadCondWait">(&g_cond, &second), 0);
            EXPECT_EQ(sce<"scePthreadMutexUnlock">(&second), 0);
        }>()),
        start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadRwlockRdlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0); }>()),
        start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadRwlockWrlock">(&g_lock) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0); }>()),
        start(guest::function<[](X64Context&) { EXPECT(sce<"scePthreadBarrierWait">(&g_barrier) <= 0); }>()),
        start(guest::function<[](X64Context&) { EXPECT_EQ(sce<"scePthreadJoin">(g_target, kNull), 0); }>()),
    };
    for (uint64_t round = 1; round <= 3; ++round) {
        for (const uint64_t t : threads) CHECK(soon([&] { return asleep(t); }));
        if (round == 2) CHECK_EQ(sce<"scePthreadMutexLock">(&g_other), 0);              // the handlers of this round wait themselves
        for (const uint64_t t : threads) {
            sys::Pthread* const p = sys::from_handle(t);
            p->pending_signal = 30;
            sys::interrupt(*p);
        }
        if (round == 2) { pause_for(300); CHECK_EQ(g_signals.load(), 6u); CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_other), 0); }
        CHECK(soon([&] { return g_signals == 6 * round; }));
    }
    for (const uint64_t t : threads) CHECK(soon([&] { return asleep(t); }));             // still there
    CHECK(sce<"scePthreadMutexUnlock">(&g_mutex) == 0 && sce<"scePthreadRwlockUnlock">(&g_lock) == 0);
    CHECK_EQ(sce<"scePthreadMutexLock">(&second), 0);
    g_ready = true;
    CHECK(sce<"scePthreadCondSignal">(&g_cond) == 0 && sce<"scePthreadMutexUnlock">(&second) == 0);
    CHECK(sce<"scePthreadBarrierWait">(&g_barrier) <= 0);
    g_flag = 1;
    for (const uint64_t t : threads) result_of(t);
    CHECK_EQ(g_signals.load(), 18u);
    sys::set_signal_delivery(nullptr);
    CHECK_EQ(sce<"scePthreadBarrierDestroy">(&g_barrier), 0);
    CHECK(sce<"scePthreadMutexDestroy">(&second) == 0 && sce<"scePthreadMutexDestroy">(&g_mutex) == 0 && sce<"scePthreadMutexDestroy">(&g_other) == 0);
    CHECK(sce<"scePthreadCondDestroy">(&g_cond) == 0 && sce<"scePthreadRwlockDestroy">(&g_lock) == 0);
}

TEST_CASE(threads_of_the_host) {
    uint64_t seen[2] = {};
    g_mutex = 0;
    CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
    std::thread a([&] {
        seen[0] = own_handle();
        EXPECT(seen[0] == own_handle() && sys::from_handle(seen[0]) == &sys::self());
        EXPECT(sce<"scePthreadMutexLock">(&g_mutex) == 0 && sce<"scePthreadMutexUnlock">(&g_mutex) == 0);       // it waits like any other
        // one may end itself the title's way too: the exception that the bridge catches for the title's threads comes out here
        uint64_t value = 0;
        try { sce<"scePthreadExit", void>(uint64_t(8)); } catch (const ThreadExit& e) { value = e.value; }
        EXPECT_EQ(value, 8u);
        seen[1] = own_handle();
        EXPECT(sys::from_handle(seen[1]) == &sys::self());
    });
    pause_for(300);
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    a.join();
    CHECK(seen[0] && !sys::from_handle(seen[0]) && !sys::from_handle(seen[1]));          // gone with the thread
    CHECK_EQ(sce<"scePthreadMutexDestroy">(&g_mutex), 0);
}

// ------------------------------------------------------------------------------------------------ a title
// Its main thread starts a worker and leaves with pthread_exit. The worker joins it, and the title ends with the worker.
static uint64_t eboot_image = 0;
static int32_t g_code = -1, g_reported = -1, g_asked = -1;
static void eboot_worker(X64Context& c) {
    const uint64_t main = c.r[RDI];
    EXPECT(sce<"scePthreadMain">() == 0);
    uint64_t result = 0;
    EXPECT_EQ(sce<"scePthreadJoin">(main, &result), 0);
    EXPECT_EQ(result, 9u);
    EXPECT(noted() == "k5");
    c.r[RAX] = 0;
    c.r[RSP] += 8;
}
static void eboot_main(X64Context&) {
    int32_t priority = 0, key = 0;
    char name[32] = {};
    const uint64_t me = own_handle();
    EXPECT(sce<"scePthreadMain">() == 1);
    EXPECT(sce<"scePthreadGetprio">(me, &priority) == 0 && priority == 600);             // the program's own parameters say so
    EXPECT(sce<"scePthreadGetname">(me, name) == 0 && std::string(name) == "TestMain");
    EXPECT_EQ(sce<"scePthreadKeyCreate">(&key, guest::function<[](X64Context& c) { note('k'); note(char(c.r[RDI])); }>()), 0);
    EXPECT_EQ(sce<"scePthreadSetspecific">(key, int64_t('5')), 0);
    start(eboot_image + 0x10, me);
    sce<"scePthreadExit", void>(uint64_t(9));
}
TEST_CASE(title) {
    noted();
    static const X64Entry functions[] = {{0, &eboot_main}, {0x10, &eboot_worker}};
    static const uint32_t count = 2;
    static const X64Module recompiled = {functions, &count, &eboot_image, "eboot"};
    nue::ps4test::ImageWriter w(nue::ps4test::ImageKind::Program, "eboot");
    for (const char* name : {"main", "worker"}) w.function(name, nue::ps4test::Bytes(16, 0x90));
    w.process_parameters({.process_name = "eboot", .main_thread_name = "TestMain", .main_thread_priority = 600, .main_thread_stack = 0x40000});
    const nue::ps4test::Bytes file = w.finish().file;
    std::string error;
    const Module* const program = load_module(file.data(), file.size(), {"/app0/eboot.bin", &recompiled}, &error);
    CHECK(program && link_modules(&error));
    CHECK_STR(error.c_str(), "");
    if (!program || !error.empty()) return;

    // destructors of thread-local objects: a module stays while others than the caller have any of it left
    CHECK_EQ(sce<"_sceKernelRtldThreadAtexitIncrement">(&error), -1);                    // in no module
    CHECK(sys::may_unload(current(), *program));
    CHECK(sce<"_sceKernelRtldThreadAtexitIncrement">(eboot_image + 0x10) == 0 && sce<"_sceKernelRtldThreadAtexitIncrement">(eboot_image) == 0);
    CHECK(!sys::may_unload(current(), *program));
    sce<"_sceKernelSetThreadAtexitCount", void>(guest::function<[](X64Context& c) { g_asked = int32_t(c.r[RDI]); c.r[RAX] = 1; }>());
    sce<"_sceKernelSetThreadAtexitReport", void>(guest::function<[](X64Context& c) { g_reported = int32_t(c.r[RDI]); }>());
    CHECK(!sys::may_unload(current(), *program) && g_asked == program->handle && g_reported == -1);
    CHECK_EQ(sce<"_sceKernelRtldThreadAtexitDecrement">(eboot_image), 0);
    CHECK(sys::may_unload(current(), *program) && g_reported == program->handle);

    set_exit_handler([](int c) { g_code = c; });
    CHECK(start_title({}));
    int code = -1;
    CHECK(wait_title(60'000, &code) && code == 0 && g_code == 0);
}

static void everything() {
    results(); timed_join(); detached(); stacks(); attributes(); order_of_the_end(); keys(); cancellation(); exit_with_a_lock(); once(); scheduling(); suspension(); interruption();
    threads_of_the_host();
}

TEST_MAIN_BEGIN
    add_system();
    RUN(results); RUN(timed_join); RUN(detached); RUN(stacks); RUN(attributes); RUN(order_of_the_end); RUN(keys); RUN(cancellation); RUN(exit_with_a_lock); RUN(once); RUN(scheduling);
    RUN(suspension); RUN(interruption); RUN(threads_of_the_host);
    const auto begun = std::chrono::steady_clock::now();
    int rounds = 1;
    while (rounds < 100 && !nue_test::failures()) { everything(); ++rounds; }
    std::printf("  %d rounds, %lld ms\n", rounds, (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count());
    RUN(title);
TEST_MAIN_END
