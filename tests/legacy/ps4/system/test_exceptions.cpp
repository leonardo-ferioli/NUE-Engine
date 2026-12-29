// Signals between the title's threads: a handler that runs in another thread while that one waits for a mutex, a collector that stops the others and reads their registers and
// stacks, what a handler sees and changes, masks, signals that are waited for, and what happens when nobody handles one. Functions are called as a title calls them: by NID.
#include "nue_test.h"
#include "support/guest.hpp"

#include "exceptions/types.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "threads/pthread.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::system::exceptions;                   // the structures and the numbers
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
static uint64_t own_handle() { return sce<"scePthreadSelf", uint64_t>(); }
static uint64_t handler_of(int32_t signal, uint64_t fresh) { return posix<"signal", uint64_t>(signal, fresh); }
template <class F> static bool fails(int32_t error, F&& call) {
    services().set_errno(0);
    const int64_t r = call();
    if (r == -1 && services().get_errno() == error) return true;
    std::printf("  answers %lld with errno %d, not %d\n", static_cast<long long>(r), services().get_errno(), error);
    return false;
}

static constexpr uint64_t kNull = 0;
struct Timespec { int64_t s, ns; };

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
template <class F> static bool soon(F&& come) {                         // generous: only a mistake takes this long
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

static Action action(uint64_t handler, int32_t flags = kRestart, std::initializer_list<int32_t> blocked = {}) {
    Action a;
    a.handler = handler;
    a.flags = flags;
    for (const int32_t s : blocked) a.mask.add(s);
    return a;
}
static void handle(int32_t signal, const Action& a) { EXPECT_EQ(posix<"sigaction">(signal, &a, kNull), 0); }
static void forget(int32_t signal) { handle(signal, Action{}); }
static SignalSet blocked_now() {
    SignalSet s;
    EXPECT_EQ(posix<"sigprocmask">(0, kNull, &s), 0);
    return s;
}
static void set_blocked(const SignalSet& s) { EXPECT_EQ(posix<"sigprocmask">(3, &s, kNull), 0); }

static std::atomic<uint32_t> g_flag{0}, g_count{0};
static std::vector<int32_t> g_order;                                    // signals in the order of their handlers, all in one thread

// ------------------------------------------------------------------------------------------------ who may handle what
TEST_CASE(installing) {
    const uint64_t nothing = guest::function<[](X64Context&) {}>();
    CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(30, nothing), 0);
    CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(30, nothing), kernel_error(kEAGAIN));
    CHECK_EQ(sce<"sceKernelRemoveExceptionHandler">(30), 0);
    CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(30, nothing), 0);
    CHECK_EQ(sce<"sceKernelRemoveExceptionHandler">(30), 0);
    for (const int32_t s : {0, 2, 5, 9, 31, 129}) {
        CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(s, nothing), kernel_error(kEINVAL));
        CHECK_EQ(sce<"sceKernelRemoveExceptionHandler">(s), kernel_error(kEINVAL));
    }
    CHECK_EQ(sce<"sceKernelRaiseException">(own_handle(), 11), kernel_error(kEINVAL));
    CHECK_EQ(sce<"sceKernelRaiseException">(&g_flag, 30), kernel_error(kESRCH));

    const Action a = action(nothing, kWithInfo, {5, 128});
    for (const int32_t s : {-1, 0, 9, 17, 32, 129}) CHECK(fails(kEINVAL, [&] { return posix<"sigaction">(s, &a, kNull); }));
    Action before;
    CHECK_EQ(posix<"sigaction">(64, &a, &before), 0);
    CHECK(before.handler == kDefault);
    CHECK_EQ(posix<"sigaction">(64, kNull, &before), 0);
    CHECK(before.handler == nothing && before.flags == kWithInfo && before.mask.has(5) && before.mask.has(128) && !before.mask.has(6));
    CHECK_EQ(handler_of(64, kIgnore), nothing);
    CHECK_EQ(handler_of(64, kDefault), uint64_t(kIgnore));
    CHECK_EQ(handler_of(9, kIgnore), uint64_t(kFailed));
}

TEST_CASE(sets) {
    SignalSet s;
    CHECK_EQ(posix<"sigfillset">(&s), 0);
    CHECK(s.has(1) && s.has(128));
    CHECK_EQ(posix<"sigemptyset">(&s), 0);
    CHECK(s.empty());
    CHECK(posix<"sigaddset">(&s, 33) == 0 && posix<"sigaddset">(&s, 128) == 0 && posix<"sigdelset">(&s, 128) == 0);
    CHECK(s.bits[0] == 0 && s.bits[1] == 1 && s.bits[3] == 0);
    CHECK(posix<"sigismember">(&s, 33) == 1 && posix<"sigismember">(&s, 34) == 0);
    CHECK(fails(kEINVAL, [&] { return posix<"sigismember">(&s, 0); }));
    CHECK(fails(kEINVAL, [&] { return posix<"sigaddset">(&s, 129); }));
}

// ------------------------------------------------------------------------------------------------ what a handler sees and changes
static UserContext* g_context = nullptr;
static bool lies_in_stack(uint64_t a) { const Thread& t = current_thread(); return a >= t.stack_low && a < t.stack_high; }

TEST_CASE(registers) {
    X64Context& c = current();
    const uint64_t handler = guest::function<[](X64Context& h) {
        ++g_count;
        const auto* const info = reinterpret_cast<const SignalInfo*>(h.r[RSI]);
        auto* const u = reinterpret_cast<UserContext*>(h.r[RDX]);
        MachineContext& m = u->machine;
        CHECK_EQ(h.r[RDI], 31);
        CHECK(info->signal == 31 && info->code == kByThread);
        CHECK(h.r[RSP] % 16 == 8 && h.r[RDX] % 64 == 0 && lies_in_stack(h.r[RSP]) && lies_in_stack(h.r[RDX]));
        CHECK(m.r12 == 0x1212 && m.rbx == 0xBB && m.r15 == 0x1515 && m.bytes == 0x480 && m.fs_base == h.fs_base);
        CHECK(m.rip != 0 && m.rsp > h.r[RSP] && m.rsp <= current_thread().stack_high);
        CHECK(m.rflags & 0x400);                                        // it was counting down when it called, and the handler counts up
        CHECK_EQ(h.df, 0);
        CHECK(m.float_state[(160 + 16 * 5) / 8] == 0x5555 && m.float_state[(576 + 16 * 5) / 8] == 0x6666);          // xmm5, and the upper half of ymm5
        CHECK(blocked_now().has(31) && blocked_now().has(6) && !blocked_now().has(7) && u->blocked.empty());
        // changes: a register, a vector, the mask of afterwards. What it does with its own registers is its own business
        m.r13 = 0x1313;
        m.rflags &= ~uint64_t(0x400);
        m.float_state[(160 + 16 * 6) / 8] = 0x7777;
        u->blocked.add(40);
        h.r[R12] = h.r[RBX] = 0;
        h.v[5] = {};
        g_context = u;
    }>();
    handle(31, action(handler, kWithInfo, {6}));
    const X64Context before = c;
    c.r[R12] = 0x1212; c.r[RBX] = 0xBB; c.r[R13] = 1; c.r[R15] = 0x1515;
    c.v[5].q[0] = 0x5555; c.v[5].q[2] = 0x6666; c.v[6].q[0] = 1;
    c.df = 1;
    g_count = 0;
    const uint64_t raise = guest::address_of("libkernel", "raise");
    CHECK_EQ(call_guest<int32_t>(c, raise, 31), 0);
    CHECK_EQ(g_count.load(), 1u);
    CHECK(c.r[R12] == 0x1212 && c.r[RBX] == 0xBB && c.r[R13] == 0x1313 && c.r[R15] == 0x1515);
    CHECK(c.v[5].q[0] == 0x5555 && c.v[5].q[2] == 0x6666 && c.v[6].q[0] == 0x7777);
    CHECK_EQ(c.df, 0);
    CHECK_EQ(c.r[RSP], before.r[RSP]);
    c = before;
    SignalSet blocked = blocked_now();
    CHECK(blocked.has(40) && !blocked.has(31) && !blocked.has(6));
    set_blocked({});
    forget(31);
}

TEST_CASE(flags) {
    // once: the second time nobody handles it, and this one means nothing to who does not
    handle(20, action(guest::function<[](X64Context&) { ++g_count; }>(), kOnce));
    g_count = 0;
    CHECK(posix<"raise">(20) == 0 && posix<"raise">(20) == 0);
    CHECK_EQ(g_count.load(), 1u);
    // not blocked while it runs: inside of itself
    static int depth = 0, deepest = 0;
    handle(33, action(guest::function<[](X64Context&) {
        deepest = std::max(deepest, ++depth);
        if (depth < 3) CHECK_EQ(posix<"raise">(33), 0);
        --depth;
    }>(), kNotBlocked));
    CHECK_EQ(posix<"raise">(33), 0);
    CHECK(deepest == 3 && depth == 0);
    // blocked while it runs: after itself
    static int times = 0;
    handle(33, action(guest::function<[](X64Context&) {
        CHECK_EQ(++depth, 1);
        if (++times < 3) CHECK_EQ(posix<"raise">(33), 0);
        --depth;
    }>()));
    CHECK_EQ(posix<"raise">(33), 0);
    CHECK_EQ(times, 3);
    forget(33);
}

TEST_CASE(own_stack) {
    static uint8_t memory[0x8000];
    static const uint64_t low = reinterpret_cast<uint64_t>(memory);
    SignalStack s{low, 1024, 0, 0}, old;
    CHECK(fails(kENOMEM, [&] { return posix<"sigaltstack">(&s, kNull); }));
    s.bytes = sizeof memory;
    CHECK_EQ(posix<"sigaltstack">(&s, &old), 0);
    CHECK_EQ(old.flags, int32_t(kNoStack));
    static const uint64_t handler = guest::function<[](X64Context& c) {
        const uint64_t signal = c.r[RDI];                               // the calls below use the register
        ++g_count;
        CHECK(c.r[RSP] > low && c.r[RSP] < low + sizeof memory);
        SignalStack now, none;
        CHECK_EQ(posix<"sigaltstack">(kNull, &now), 0);
        CHECK(now.address == low && now.flags == kStackInUse);
        CHECK(fails(kEPERM, [&] { return posix<"sigaltstack">(&none, kNull); }));
        if (signal == 33) CHECK_EQ(posix<"raise">(34), 0);              // it is on that stack already, and stays on it
    }>();
    handle(33, action(handler, kOnStack));
    handle(34, action(handler, kOnStack));
    g_count = 0;
    CHECK_EQ(posix<"raise">(33), 0);
    CHECK_EQ(g_count.load(), 2u);
    CHECK_EQ(posix<"sigaltstack">(kNull, &old), 0);
    CHECK(old.flags == 0 && old.bytes == sizeof memory);
    s.flags = kNoStack;
    CHECK_EQ(posix<"sigaltstack">(&s, kNull), 0);
    forget(33);
    forget(34);
}

// ------------------------------------------------------------------------------------------------ masks
TEST_CASE(masks) {
    const uint64_t handler = guest::function<[](X64Context& c) { g_order.push_back(int32_t(c.r[RDI])); }>();
    for (const int32_t s : {33, 34, 35}) handle(s, action(handler));
    g_order.clear();
    SignalSet three, old, waiting;
    for (const int32_t s : {9, 33, 34, 35}) three.add(s);               // SIGKILL among them, which nobody can block
    CHECK_EQ(posix<"sigprocmask">(1, &three, &old), 0);
    CHECK(old.empty() && blocked_now().has(33) && !blocked_now().has(9));
    CHECK(posix<"raise">(35) == 0 && posix<"raise">(33) == 0 && posix<"raise">(33) == 0 && g_order.empty());
    CHECK_EQ(posix<"sigpending">(&waiting), 0);
    CHECK(waiting.has(33) && waiting.has(35) && !waiting.has(34));
    SignalSet one;
    one.add(35);
    CHECK_EQ(posix<"pthread_sigmask">(2, &one, &old), 0);               // at once, before this returns
    CHECK(old.has(35) && g_order == std::vector<int32_t>{35});
    set_blocked({});
    CHECK(g_order == (std::vector<int32_t>{35, 33}));                   // sent twice, waited once
    CHECK(fails(kEINVAL, [&] { return posix<"sigprocmask">(4, &one, kNull); }));
    CHECK_EQ(posix<"pthread_sigmask">(4, &one, kNull), kEINVAL);
    CHECK_EQ(posix<"sigprocmask">(4, kNull, &old), 0);                  // without a new mask, nobody looks at what to do with it
    CHECK_EQ(sce<"sigblock">(1u << 20), 0);
    CHECK_EQ(sce<"sigsetmask">(0), 1 << 20);
    for (const int32_t s : {33, 34, 35}) forget(s);
}

// ------------------------------------------------------------------------------------------------ another thread, which waits for a mutex
static uint64_t g_mutex = 0, g_handled_by = 0;
TEST_CASE(in_a_thread_that_waits) {
    const uint64_t handler = guest::function<[](X64Context& c) {
        EXPECT_EQ(c.r[RDI], 30u);
        const auto* const u = reinterpret_cast<const UserContext*>(c.r[RSI]);           // the console's kind of handler has no siginfo
        EXPECT(u->machine.rsp > c.r[RSP] && u->machine.rsp < current_thread().stack_high);
        g_handled_by = own_handle();
        ++g_count;
    }>();
    CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(30, handler), 0);
    CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
    g_count = 0;
    g_flag = 0;
    const uint64_t t = start(guest::function<[](X64Context& c) {
        EXPECT_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);
        g_flag = 1;
        EXPECT_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
        c.r[RAX] = 8;
    }>());
    for (uint32_t round = 1; round <= 100; ++round) {
        CHECK(soon([&] { return asleep(t); }));
        CHECK_EQ(sce<"sceKernelRaiseException">(t, 30), 0);
        CHECK(soon([&] { return g_count == round; }));
        CHECK(g_handled_by == t && g_flag == 0);                        // and it waits again
    }
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    CHECK_EQ(result_of(t), 8u);
    CHECK_EQ(g_flag.load(), 1u);
    CHECK_EQ(sce<"sceKernelRaiseException">(t, 30), kernel_error(kESRCH));
    CHECK_EQ(sce<"sceKernelRemoveExceptionHandler">(30), 0);
}

// What a garbage collector does with it: every other thread stops in the handler, tells where its stack begins, and goes on when it is told. The references are in registers and
// on the stacks, and all have to be found.
static constexpr int kMutators = 4;
static uint64_t g_stopped[kMutators][2] = {};                           // from here to there: the stack with its registers in it
static uint64_t g_arrived = 0, g_resume = 0;                            // semaphores
static std::atomic<bool> g_over{false};
static uint64_t g_mutators[kMutators] = {};
static bool finds(int thread, uint64_t reference) {
    for (uint64_t at = g_stopped[thread][0]; at + 8 <= g_stopped[thread][1]; at += 8) if (x64_load_plain<uint64_t>(at) == reference) return true;
    return false;
}
TEST_CASE(collector) {
    CHECK(sce<"sceKernelCreateSema">(&g_arrived, "arrived", 1, 0, kMutators, kNull) == 0 && sce<"sceKernelCreateSema">(&g_resume, "resume", 1, 0, kMutators, kNull) == 0);
    const uint64_t handler = guest::function<[](X64Context& c) {
        const uint64_t me = own_handle(), context = c.r[RSI];
        const auto i = std::find(std::begin(g_mutators), std::end(g_mutators), me) - std::begin(g_mutators);
        EXPECT(i < kMutators);
        if (i >= kMutators) return;
        g_stopped[i][0] = context;                                      // it lies below the stack, so the registers are in the same range
        g_stopped[i][1] = current_thread().stack_high;
        EXPECT_EQ(sce<"sceKernelSignalSema">(g_arrived, 1), 0);
        EXPECT_EQ(sce<"sceKernelWaitSema">(g_resume, 1, kNull), 0);
        EXPECT_EQ(sce<"sceKernelSignalSema">(g_arrived, 1), 0);         // it goes on: without this it could take, in the next round, what lets another one go on in this
    }>();
    CHECK_EQ(sce<"sceKernelInstallExceptionHandler">(30, handler), 0);
    g_over = false;
    g_flag = 0;
    CHECK_EQ(sce<"scePthreadMutexLock">(&g_mutex), 0);                  // the first of them waits for this one all the time
    const uint64_t mutator = guest::function<[](X64Context& c) {
        const uint64_t i = c.r[RDI], reference = 0xABCDEF00'00000000 + i;
        c.r[R14] = reference + 0x100;                                   // one in a register, one on the stack
        x64_push64(c, reference);
        ++g_flag;
        if (i == 0) EXPECT(sce<"scePthreadMutexLock">(&g_mutex) == 0 && sce<"scePthreadMutexUnlock">(&g_mutex) == 0);
        while (!g_over) sce<"scePthreadYield", void>();
        EXPECT_EQ(c.r[R14], reference + 0x100);
        c.r[RSP] += 8;
        c.r[RAX] = i;
    }>();
    for (int i = 0; i < kMutators; ++i) CHECK_EQ(sce<"scePthreadCreate">(&g_mutators[i], kNull, mutator, i, "mutator"), 0);
    CHECK(soon([] { return g_flag == kMutators; }));
    for (int round = 0; round < 100; ++round) {
        for (const uint64_t t : g_mutators) CHECK_EQ(sce<"sceKernelRaiseException">(t, 30), 0);
        for (int i = 0; i < kMutators; ++i) CHECK_EQ(sce<"sceKernelWaitSema">(g_arrived, 1, kNull), 0);
        for (int i = 0; i < kMutators; ++i) CHECK(finds(i, 0xABCDEF00'00000000 + uint64_t(i)) && finds(i, 0xABCDEF00'00000100 + uint64_t(i)) && !finds(i, 0xABCDEF00'00000200));
        CHECK_EQ(sce<"sceKernelSignalSema">(g_resume, kMutators), 0);
        for (int i = 0; i < kMutators; ++i) CHECK_EQ(sce<"sceKernelWaitSema">(g_arrived, 1, kNull), 0);
    }
    g_over = true;
    CHECK_EQ(sce<"scePthreadMutexUnlock">(&g_mutex), 0);
    for (int i = 0; i < kMutators; ++i) CHECK_EQ(result_of(g_mutators[i]), uint64_t(i));
    CHECK_EQ(sce<"sceKernelRemoveExceptionHandler">(30), 0);
    CHECK(sce<"sceKernelDeleteSema">(g_arrived) == 0 && sce<"sceKernelDeleteSema">(g_resume) == 0 && sce<"scePthreadMutexDestroy">(&g_mutex) == 0);
}

TEST_CASE(a_handler_that_ends_its_thread) {
    handle(33, action(guest::function<[](X64Context&) { sce<"scePthreadExit", void>(uint64_t(77)); }>()));
    const uint64_t t = start(guest::function<[](X64Context&) {
        SignalSet nothing;
        posix<"sigsuspend">(&nothing);
        EXPECT(false);                                                  // it does not come back
    }>());
    CHECK(soon([&] { return asleep(t); }));
    CHECK_EQ(posix<"pthread_kill">(t, 33), 0);
    CHECK_EQ(result_of(t), 77u);
    forget(33);
    // the object is used again for another thread, which knows nothing of the signals of the first
    const uint64_t second = start(guest::function<[](X64Context& c) { SignalSet w; EXPECT_EQ(posix<"sigpending">(&w), 0); c.r[RAX] = blocked_now().empty() && w.empty(); }>());
    CHECK_EQ(result_of(second), 1u);
}

// ------------------------------------------------------------------------------------------------ signals that are waited for
TEST_CASE(waited_for) {
    SignalSet wanted;
    wanted.add(40);
    wanted.add(41);
    static SignalSet both;
    both = wanted;
    // one after the other, whoever sends them: a thread, the process, with a value
    const uint64_t t = start(guest::function<[](X64Context& c) {
        set_blocked(both);
        int32_t first = 0;
        EXPECT_EQ(posix<"sigwait">(&both, &first), 0);
        SignalInfo info{};
        const int32_t second = posix<"sigwaitinfo">(&both, &info);
        EXPECT(second == info.signal && info.code == kByQueue && info.value == 0x1234'5678'9ABC);
        c.r[RAX] = uint64_t(first * 1000 + second);
    }>());
    CHECK(soon([&] { return asleep(t); }));
    CHECK_EQ(posix<"pthread_kill">(t, 40), 0);
    set_blocked(wanted);                                                // so that it goes to the other one, who waits for it
    CHECK(soon([&] { return asleep(t); }));
    const int32_t me = sce<"getpid">();
    CHECK(soon([&] {                                                    // the thread may be on its way from the first to the second
        SignalSet mine;
        CHECK_EQ(posix<"sigqueue">(me, 41, uint64_t(0x1234'5678'9ABC)), 0);
        CHECK_EQ(posix<"sigpending">(&mine), 0);
        SignalInfo info;
        const Timespec now{0, 0};
        if (mine.has(41)) CHECK_EQ(posix<"sigtimedwait">(&wanted, &info, &now), 41);
        return !mine.has(41);
    }));
    CHECK_EQ(result_of(t), 40041u);
    CHECK(fails(kESRCH, [&] { return posix<"sigqueue">(me + 1, 41, uint64_t(0)); }));

    SignalInfo info;
    const Timespec now{0, 0}, moment{0, 2'000'000}, wrong{0, 1'000'000'000};
    CHECK(fails(kEAGAIN, [&] { return posix<"sigtimedwait">(&wanted, &info, &now); }));
    CHECK(fails(kEAGAIN, [&] { return posix<"sigtimedwait">(&wanted, &info, &moment); }));
    CHECK(fails(kEINVAL, [&] { return posix<"sigtimedwait">(&wanted, &info, &wrong); }));
    CHECK_EQ(posix<"raise">(41), 0);
    CHECK_EQ(posix<"sigtimedwait">(&wanted, &info, &now), 41);
    set_blocked({});
}

TEST_CASE(suspended) {
    handle(33, action(guest::function<[](X64Context&) { ++g_count; }>()));
    g_count = 0;
    g_flag = 0;
    const uint64_t t = start(guest::function<[](X64Context& c) {
        SignalSet one, nothing;
        one.add(33);
        set_blocked(one);
        ++g_flag;
        for (int i = 0; i < 50; ++i) {                                  // blocked outside of the wait, let through inside
            EXPECT(fails(kEINTR, [&] { return posix<"sigsuspend">(&nothing); }));
            EXPECT_EQ(g_count.load(), uint32_t(i + 1));
            EXPECT(blocked_now().has(33));
            ++g_flag;
        }
        c.r[RAX] = 1;
    }>());
    for (uint32_t i = 0; i < 50; ++i) {
        CHECK(soon([&] { return g_flag == i + 1; }));
        CHECK_EQ(posix<"pthread_kill">(t, 33), 0);
    }
    CHECK_EQ(result_of(t), 1u);
    forget(33);
}

// ------------------------------------------------------------------------------------------------ nobody handles it
TEST_CASE(unhandled) {
    CHECK(posix<"raise">(20) == 0 && posix<"raise">(23) == 0 && posix<"raise">(0) == 0);                 // a child, input: they mean nothing to who does not ask
    CHECK_EQ(handler_of(15, kIgnore), uint64_t(kDefault));
    CHECK_EQ(posix<"raise">(15), 0);
    CHECK_EQ(handler_of(15, kDefault), uint64_t(kIgnore));
    CHECK(fails(kEINVAL, [] { return posix<"raise">(129); }));
    CHECK_EQ(posix<"pthread_kill">(own_handle(), 129), kEINVAL);
    CHECK_EQ(posix<"pthread_kill">(&g_flag, 0), kESRCH);
    CHECK_EQ(posix<"kill">(sce<"getpid">(), 0), 0);
    X64Context& c = current();
    const X64Context before = c;
    std::string text;
    {
        guest::Stops stops;
        try { posix<"raise">(15); } catch (const guest::Stopped& s) { text = s.text; }
    }
    c = before;
    CHECK(text.find("signal 15 ends the title") != std::string::npos);
}

TEST_MAIN_BEGIN
    add_system();
    RUN(installing);
    RUN(sets);
    RUN(registers);
    RUN(flags);
    RUN(own_stack);
    RUN(masks);
    RUN(in_a_thread_that_waits);
    RUN(collector);
    RUN(a_handler_that_ends_its_thread);
    RUN(waited_for);
    RUN(suspended);
    RUN(unhandled);
TEST_MAIN_END
