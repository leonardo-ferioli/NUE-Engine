// Event queues: user events that stay and user events that are taken, timers, the queue's order, kevent with all it can be told, descriptors that become
// ready, events that other modules put in and set off from threads of their own, deleting a queue that somebody waits for, and makers and takers that lose
// nothing while everybody is interrupted all the time. Functions are called as a title calls them: by NID, through the tables. Everything runs many times in
// one process.
#include "nue_test.h"
#include "support/guest.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "sync/descriptor_events.hpp"
#include "threads/pthread.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

using namespace nue::legacy::ps4;
namespace sys = nue::legacy::ps4::system;

// The harness counts without a lock. Here threads check, too.
static std::mutex g_checking;
#undef CHECK
#undef CHECK_EQ
#define CHECK(...) do { const bool good_ = (__VA_ARGS__); std::lock_guard checking_(g_checking); ++nue_test::checks(); \
    if (!good_) { ++nue_test::failures(); std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); } } while (0)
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
static constexpr uint64_t kNull = 0;
static constexpr int kThreads = 8;
struct Timespec { int64_t s, ns; };

static uint64_t now_us() { return sce<"sceKernelGetProcessTime", uint64_t>(); }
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

static constexpr int32_t kBad = kernel_error(kEINVAL), kLate = kernel_error(kETIMEDOUT), kClosed = kernel_error(kEBADF), kMissing = kernel_error(kENOENT);
enum : uint16_t {
    kAdd = 1, kDelete = 2, kEnable = 4, kDisable = 8, kOnce = 0x10, kEdge = 0x20, kReceipt = 0x40, kDispatch = 0x80, kError = 0x4000, kEnd = 0x8000,
};
enum : int16_t { kReadable = -1, kWritable = -2, kFile = -4, kTimer = -7, kUser = -11, kVideo = -13, kGraphics = -14, kFineTimer = -15 };
static constexpr uint32_t kTrigger = 0x01000000, kAnd = 0x40000000, kOr = 0x80000000, kCopy = 0xC0000000;

static uint64_t g_queue = 0;
static uint64_t new_queue() {
    uint64_t queue = 0;
    CHECK_EQ(sce<"sceKernelCreateEqueue">(&queue, "events"), 0);
    return queue;
}
static int32_t delete_queue(uint64_t queue) { return sce<"sceKernelDeleteEqueue">(queue); }

// Waits for up to `room` events; without a time, for ever.
struct Got { int32_t error = 0, count = -1; KernelEvent events[8]{}; };
static Got wait(uint64_t queue, int32_t room = 8, int64_t microseconds = -1) {
    Got g;
    const uint32_t time = uint32_t(microseconds);
    g.error = sce<"sceKernelWaitEqueue">(queue, g.events, room, &g.count, microseconds < 0 ? nullptr : &time);
    CHECK((g.error == 0) == (g.count > 0) && g.count <= room);
    return g;
}
static Got look(uint64_t queue, int32_t room = 8) { return wait(queue, room, 0); }
static bool nothing(uint64_t queue) { const Got g = look(queue); return g.error == kLate && g.count == 0; }
static bool is(const KernelEvent& e, uint64_t ident, int16_t filter, uint64_t user) { return e.ident == ident && e.filter == filter && e.user == user; }

static int32_t change(uint64_t queue, KernelEvent c) { return posix<"kevent">(int32_t(queue), &c, 1, kNull, 0, kNull) ? services().get_errno() : 0; }

TEST_CASE(queue_rules) {
    uint64_t queue = 0;
    KernelEvent events[2]{};
    int32_t count = 7;
    CHECK(sce<"sceKernelCreateEqueue">(kNull, "events") == kBad && sce<"sceKernelCreateEqueue">(&queue, kNull) == kBad);
    CHECK_EQ(sce<"sceKernelCreateEqueue">(&queue, "a name of exactly 32 characters."), kernel_error(kENAMETOOLONG));
    queue = new_queue();
    CHECK(queue > 2 && sce<"sceKernelGetKqueueFromEqueue">(queue) == int32_t(queue));
    CHECK(sce<"sceKernelWaitEqueue">(queue, events, 0, &count, kNull) == kBad && count == 0);
    CHECK_EQ(sce<"sceKernelWaitEqueue">(queue, kNull, 1, &count, kNull), kernel_error(kEFAULT));
    CHECK_EQ(sce<"sceKernelWaitEqueue">(queue, events, 1, kNull, kNull), kernel_error(kEFAULT));
    CHECK(nothing(queue));
    const uint64_t before = now_us();
    CHECK_EQ(wait(queue, 8, 1500).error, kLate);
    CHECK(now_us() - before >= 1500 && now_us() - before < 10'000'000);
    CHECK(delete_queue(queue) == 0 && delete_queue(queue) == kClosed && sce<"sceKernelAddUserEvent">(queue, 1) == kClosed);
    count = 7;
    CHECK(sce<"sceKernelWaitEqueue">(queue, events, 2, &count, kNull) == kClosed && count == 0);
    CHECK_EQ(sce<"sceKernelWaitEqueue">(kNull, events, 2, &count, kNull), kClosed);
}

TEST_CASE(user_events) {
    const uint64_t q = new_queue();
    for (const int id : {1, 2}) CHECK_EQ(sce<"sceKernelAddUserEvent">(q, id), 0);
    for (const int id : {3, 4}) CHECK_EQ(sce<"sceKernelAddUserEventEdge">(q, id), 0);
    CHECK(nothing(q) && sce<"sceKernelTriggerUserEvent">(q, 5, uint64_t(1)) == kMissing);
    for (const int id : {3, 1, 4, 3}) CHECK_EQ(sce<"sceKernelTriggerUserEvent">(q, id, uint64_t(id * 10)), 0);              // twice the same is once
    Got g = look(q, 2);
    CHECK(g.count == 2 && is(g.events[0], 3, kUser, 30) && is(g.events[1], 1, kUser, 10));
    g = look(q);                                                                       // the edge is gone; the other one stays, behind what nobody has got yet
    CHECK(g.count == 2 && is(g.events[0], 4, kUser, 40) && is(g.events[1], 1, kUser, 10));
    CHECK_EQ(sce<"sceKernelTriggerUserEvent">(q, 2, uint64_t(20)), 0);
    g = look(q, 1);
    CHECK(g.count == 1 && is(g.events[0], 1, kUser, 10));
    g = look(q, 1);
    CHECK(g.count == 1 && is(g.events[0], 2, kUser, 20));                              // in turns
    CHECK(sce<"sceKernelDeleteUserEvent">(q, 1) == 0 && sce<"sceKernelDeleteUserEvent">(q, 1) == kMissing);
    CHECK(sce<"sceKernelDeleteUserEvent">(q, 2) == 0 && nothing(q));
    // what is read of an event
    KernelEvent e{uint64_t(int64_t(-3)), kUser, kEdge, 0x16, uint64_t(int64_t(-9)), 0x1234'5678'9ABC};
    CHECK(sce<"sceKernelGetEventId", uint64_t>(&e) == e.ident && sce<"sceKernelGetEventFilter">(&e) == -11 && sce<"sceKernelGetEventFflags">(&e) == 0x16);
    CHECK(sce<"sceKernelGetEventData", int64_t>(&e) == -9 && sce<"sceKernelGetEventUserData", uint64_t>(&e) == e.user);
    CHECK_EQ(sce<"sceKernelGetEventError">(&e), kBad);
    e.fflags = 0;
    CHECK_EQ(sce<"sceKernelGetEventError">(&e), 0);
    CHECK_EQ(delete_queue(q), 0);
}

TEST_CASE(timers) {
    const uint64_t q = new_queue();
    uint64_t before = now_us();
    CHECK_EQ(sce<"sceKernelAddTimerEvent">(q, 7, 2000u, uint64_t(70)), 0);
    uint64_t times = 0;
    while (times < 3) {                                                                // every two milliseconds, however late this thread comes
        const Got g = wait(q);
        CHECK(g.count == 1 && is(g.events[0], 7, kTimer, 70) && g.events[0].data >= 1);
        times += g.events[0].data;
        CHECK(now_us() - before >= times * 2000 - 1);
    }
    before = now_us();
    while (now_us() - before < 6100) std::this_thread::yield();
    CHECK(look(q).events[0].data >= 3);                                                // nobody looked, and it counted
    CHECK(sce<"sceKernelDeleteTimerEvent">(q, 7) == 0 && sce<"sceKernelDeleteTimerEvent">(q, 7) == kMissing && nothing(q));
    // the fine ones happen once
    const Timespec late{0, 4'000'000}, early{0, 700'000}, wrong{0, 1'000'000'000};
    before = now_us();
    CHECK(sce<"sceKernelAddHRTimerEvent">(q, 1, &late, uint64_t(1)) == 0 && sce<"sceKernelAddHRTimerEvent">(q, 2, &early, uint64_t(2)) == 0);
    CHECK_EQ(sce<"sceKernelAddHRTimerEvent">(q, 3, &wrong, kNull), kBad);
    const uint64_t added = now_us();
    while (now_us() - added <= 4000) std::this_thread::yield();
    const Got g = wait(q);
    const bool in_time = added - before < 3000;                                        // or this thread was away for so long that the first is really earlier
    CHECK(g.count == 2 && (!in_time || (is(g.events[0], 2, kFineTimer, 2) && is(g.events[1], 1, kFineTimer, 1))));         // in the order of their time
    CHECK(sce<"sceKernelDeleteHRTimerEvent">(q, 1) == kMissing && nothing(q));
    before = now_us();
    CHECK_EQ(sce<"sceKernelAddHRTimerEvent">(q, 2, &early, uint64_t(2)), 0);
    CHECK(wait(q).count == 1 && now_us() - before >= 700);
    CHECK(sce<"sceKernelAddHRTimerEvent">(q, 1, &late, uint64_t(1)) == 0 && sce<"sceKernelDeleteHRTimerEvent">(q, 1) == 0);
    CHECK_EQ(wait(q, 8, 5000).error, kLate);
    // one that comes while somebody waits for ever already
    g_queue = q;
    const uint64_t t = start(guest::function<[](X64Context&) { CHECK_EQ(wait(g_queue).count, 1); }>());
    CHECK(soon([t] { return asleep(t); }));
    CHECK_EQ(sce<"sceKernelAddTimerEvent">(q, 7, 1000u, kNull), 0);
    result_of(t);
    CHECK_EQ(delete_queue(q), 0);
}

TEST_CASE(deleted) {
    static const uint64_t waits = guest::function<[](X64Context&) { CHECK_EQ(wait(g_queue).error, kClosed); }>();
    g_queue = new_queue();
    std::vector<uint64_t> threads = start_waiting(waits, 3);
    CHECK_EQ(delete_queue(g_queue), 0);
    join_all(threads);
    // the way a title's close(fd) does it
    g_queue = new_queue();
    threads = start_waiting(waits, 3);
    Descriptor d;
    CHECK(services().find_descriptor(int32_t(g_queue), d) && d.close && d.read(d.object, nullptr, 1) == -kENXIO);
    services().remove_descriptor(int32_t(g_queue));
    d.close(d.object);
    join_all(threads);
    CHECK_EQ(delete_queue(g_queue), kClosed);
}

// ------------------------------------------------------------------------------------------------ kevent
TEST_CASE(kevent_changes) {
    const int32_t made = posix<"kqueue">();
    CHECK(made > 2);
    const uint64_t q = uint64_t(made);
    KernelEvent out[4]{};
    CHECK(change(99999, {1, kUser, kAdd, 0, 0, 0}) == kEBADF && change(q, {1, kUser, 0, 0, 0, 0}) == kENOENT && change(q, {1, -5, kAdd, 0, 0, 0}) == kEINVAL);
    // bits of a user event: kept, added, taken
    CHECK(change(q, {1, kUser, kAdd | kEdge, 0xF0, 0, 5}) == 0 && change(q, {1, kUser, 0, kOr | 0x0F, 0, 5}) == 0 && nothing(q));
    CHECK_EQ(change(q, {1, kUser, 0, kAnd | kTrigger | 0x3C, 77, 6}), 0);
    Got g = look(q);
    CHECK(g.count == 1 && is(g.events[0], 1, kUser, 6) && g.events[0].fflags == 0x3C && g.events[0].data == 77 && g.events[0].flags == kEdge);
    CHECK(change(q, {1, kUser, 0, kCopy | kTrigger | 1, 0, 0}) == 0 && change(q, {1, kUser, kEdge, 0, 0, 0}) == 0 && nothing(q));                 // taken back
    // off, and on again: what happened in between is there
    CHECK(change(q, {1, kUser, kDisable, 0, 0, 0}) == 0 && change(q, {1, kUser, 0, kTrigger, 0, 0}) == 0 && nothing(q));
    CHECK(change(q, {1, kUser, kEnable, 0, 0, 0}) == 0 && look(q).count == 1 && nothing(q));
    // once: it goes with the first look. Dispatch: it is off after it
    CHECK(change(q, {2, kUser, kAdd | kOnce, 0, 0, 0}) == 0 && change(q, {2, kUser, 0, kTrigger, 0, 0}) == 0 && look(q).count == 1);
    CHECK_EQ(change(q, {2, kUser, 0, kTrigger, 0, 0}), kENOENT);
    CHECK(change(q, {3, kUser, kAdd | kDispatch, 0, 0, 0}) == 0 && change(q, {3, kUser, 0, kTrigger, 0, 0}) == 0 && look(q).count == 1 && nothing(q));
    CHECK(change(q, {3, kUser, kEnable, 0, 0, 0}) == 0 && look(q).count == 1 && change(q, {3, kUser, kDelete, 0, 0, 0}) == 0);
    // several at once: what fails is told where there is room, and what follows is done all the same
    const KernelEvent several[4] = {{9, kUser, kDelete, 0, 0, 91}, {0, 0, 0, 0, 0, 0}, {4, kUser, kAdd, 0, 0, 0}, {4, kUser, kReceipt, kTrigger, 0, 41}};
    CHECK_EQ(posix<"kevent">(made, several, 4, out, 4, kNull), 2);
    CHECK(is(out[0], 9, kUser, 91) && out[0].flags == kError && out[0].data == kENOENT);
    CHECK(is(out[1], 4, kUser, 41) && out[1].flags == kError && out[1].data == 0);
    CHECK(posix<"kevent">(made, kNull, 0, out, 4, kNull) == 1 && is(out[0], 4, kUser, 41));
    CHECK(posix<"kevent">(made, several, 4, kNull, 0, kNull) == -1 && services().get_errno() == kENOENT);
    CHECK_EQ(change(q, {4, kUser, kDelete, 0, 0, 0}), 0);
    // times
    const Timespec none{0, 0}, little{0, 1'500'000}, wrong{0, -1};
    const uint64_t before = now_us();
    CHECK(posix<"kevent">(made, kNull, 0, out, 4, &none) == 0 && posix<"kevent">(made, kNull, 0, out, 4, &little) == 0 && now_us() - before >= 1500);
    CHECK(posix<"kevent">(made, kNull, 0, out, 4, &wrong) == -1 && services().get_errno() == kEINVAL);
    CHECK_EQ(posix<"kevent">(made, kNull, 0, kNull, 0, kNull), 0);
    const struct { int64_t seconds; uint64_t fraction; } four_ms = {0, uint64_t(1) << 56};       // 1/256 of a second, as the fine timers take it here
    const KernelEvent timer[2] = {{5, kTimer, kAdd | kOnce, 0, 2, 50}, {6, kFineTimer, kAdd | kOnce, 0, reinterpret_cast<uint64_t>(&four_ms), 60}};
    CHECK_EQ(posix<"kevent">(made, timer, 2, kNull, 0, kNull), 0);
    CHECK(posix<"kevent">(made, kNull, 0, out, 1, kNull) == 1 && is(out[0], 5, kTimer, 50) && out[0].data == 1 && now_us() - before >= 3500);
    CHECK(posix<"kevent">(made, kNull, 0, out, 1, kNull) == 1 && is(out[0], 6, kFineTimer, 60) && now_us() - before >= 5400 && nothing(q));
    CHECK_EQ(delete_queue(q), 0);
}

// ------------------------------------------------------------------------------------------------ descriptors
struct Socket { std::atomic<int32_t> state{0}; };                                      // 1 readable, 4 writable, 16 the other side is gone
static int32_t open_socket(Socket& socket) {
    Descriptor d;
    d.object = &socket;
    d.poll = [](void* object, int32_t wanted, int64_t) -> int32_t { return static_cast<Socket*>(object)->state & (wanted | 16); };
    return services().add_descriptor(d);
}

TEST_CASE(sockets) {
    Socket socket;
    const uint64_t q = new_queue();
    const int32_t fd = open_socket(socket);
    const uint64_t id = uint64_t(fd);
    CHECK(fd > 2 && sce<"sceKernelAddReadEvent">(q, fd, kNull, uint64_t(1)) == 0 && sce<"sceKernelAddWriteEvent">(q, fd, kNull, uint64_t(2)) == 0);
    CHECK(nothing(q));
    CHECK_EQ(sce<"sceKernelAddReadEvent">(q, -1, kNull, kNull), kClosed);
    socket.state = 1;
    Got g = look(q);
    CHECK(g.count == 1 && is(g.events[0], id, kReadable, 1) && g.events[0].data >= 1 && !(g.events[0].flags & kEnd));
    socket.state = 4;
    g = look(q);
    CHECK(g.count == 1 && is(g.events[0], id, kWritable, 2) && g.events[0].data >= 1);
    socket.state = 0;
    CHECK(nothing(q) && sce<"sceKernelDeleteWriteEvent">(q, fd) == 0 && sce<"sceKernelDeleteWriteEvent">(q, fd) == kMissing);
    socket.state = 16;
    g = look(q);
    CHECK(g.count == 1 && is(g.events[0], id, kReadable, 1) && (g.events[0].flags & kEnd));
    socket.state = 0;
    g_queue = q;
    const uint64_t t = start(guest::function<[](X64Context&) { const Got got = wait(g_queue); CHECK(got.count == 1 && got.events[0].filter == kReadable); }>());
    CHECK(soon([t] { return asleep(t); }));
    socket.state = 1;                                                                  // nobody tells the queue
    result_of(t);
    services().remove_descriptor(fd);                                                  // closed, and its events go with it
    CHECK(nothing(q) && sce<"sceKernelDeleteReadEvent">(q, fd) == kClosed);
    // a queue is one, too: there is something to read from it when there is an event
    const uint64_t inner = new_queue();
    CHECK(sce<"sceKernelAddReadEvent">(q, int32_t(q), kNull, kNull) == kBad && sce<"sceKernelAddReadEvent">(q, int32_t(inner), kNull, uint64_t(3)) == 0);
    CHECK(sce<"sceKernelAddUserEvent">(inner, 1) == 0 && nothing(q) && sce<"sceKernelTriggerUserEvent">(inner, 1, uint64_t(9)) == 0);
    CHECK(look(q).count == 1 && is(look(inner).events[0], 1, kUser, 9));
    CHECK(sce<"sceKernelDeleteUserEvent">(inner, 1) == 0 && nothing(q) && delete_queue(inner) == 0 && nothing(q) && delete_queue(q) == 0);
}

static std::atomic<int64_t> g_left{0};
TEST_CASE(files) {
    static constexpr int32_t kFd = 40'000;                                             // no part of the layer gives such a number out
    const uint64_t q = new_queue(), id = kFd;
    sys::sync::set_file_events({});
    CHECK_EQ(sce<"sceKernelAddReadEvent">(q, kFd, kNull, kNull), kernel_error(kENOSYS));     // nobody knows files: it does not pretend
    sys::sync::set_file_events({[](int32_t number, uint64_t& bytes) -> int32_t {
        if (number != kFd || g_left < 0) return kEBADF;
        bytes = uint64_t(g_left);
        return 0;
    }});
    g_left = 0;
    CHECK(sce<"sceKernelAddReadEvent">(q, kFd + 1, kNull, kNull) == kClosed && sce<"sceKernelAddReadEvent">(q, kFd, kNull, uint64_t(1)) == 0 && nothing(q));
    g_left = 300;
    Got g = look(q);
    CHECK(g.count == 1 && is(g.events[0], id, kReadable, 1) && g.events[0].data == 300);
    g_left = 0;                                                                        // read to its end
    CHECK(nothing(q) && sce<"sceKernelAddWriteEvent">(q, kFd, kNull, uint64_t(2)) == 0);
    g = look(q);                                                                       // a file never keeps anybody waiting
    CHECK(g.count == 1 && is(g.events[0], id, kWritable, 2) && sce<"sceKernelDeleteWriteEvent">(q, kFd) == 0);
    // what happens to a file
    CHECK(sce<"sceKernelAddFileEvent">(q, kFd, 0x80u, kNull) == kBad && sce<"sceKernelAddFileEvent">(q, kFd, 7u, uint64_t(3)) == 0 && nothing(q));
    sys::sync::file_changed(kFd, sys::sync::kNoteRename);                              // not asked for
    CHECK(nothing(q));
    sys::sync::file_changed(kFd, sys::sync::kNoteWrite);
    sys::sync::file_changed(kFd, sys::sync::kNoteExtend | sys::sync::kNoteRename);
    g = look(q);
    CHECK(g.count == 1 && is(g.events[0], id, kFile, 3) && g.events[0].fflags == 6);
    CHECK(sce<"sceKernelDeleteFileEvent">(q, kFd) == 0 && nothing(q));
    g_left = -1;                                                                       // closed
    CHECK(nothing(q) && sce<"sceKernelDeleteReadEvent">(q, kFd) == kClosed && delete_queue(q) == 0);
}

// ------------------------------------------------------------------------------------------------ what the graphics part does, from a thread of the host
TEST_CASE(other_modules) {
    const uint64_t q = new_queue(), other = new_queue();
    const Services& s = services();
    CHECK_EQ(s.add_event(99'999, {0, kVideo, kAdd, 0, 0, 0}), kClosed);
    CHECK(s.add_event(q, {0, kVideo, kAdd, 0, 0, 5}) == 0 && s.add_event(other, {0, kVideo, kAdd, 0, 0, 6}) == 0);
    CHECK(s.add_event(q, {0x40, kGraphics, kAdd, 0, 0, 7}) == 0 && nothing(q));
    const auto from_outside = [&s](int times, uint64_t ident, int16_t filter, uint64_t data) {
        std::thread([&] { for (int i = 0; i < times; ++i) s.trigger_event(ident, filter, 0, data); }).join();
    };
    // flips: the argument of the last one in the upper 48 bits, below it how many there were, and below that the time
    from_outside(3, 0, kVideo, 0x1234'5678'9ABC'0000);
    Got g = look(q);
    CHECK(g.count == 1 && is(g.events[0], 0, kVideo, 5) && g.events[0].data >> 16 == 0x1234'5678'9ABC && (g.events[0].data >> 12 & 0xF) == 3);
    CHECK(nothing(q) && is(look(other).events[0], 0, kVideo, 6));                      // each queue has it, and it is taken once from each
    from_outside(1, 0, kVideo, 0);
    CHECK_EQ(look(q).events[0].data >> 12, 1u);
    from_outside(20, 0, kVideo, 0);
    CHECK_EQ(look(q).events[0].data >> 12, 15u);                                       // there is no room to count further
    // ends of the graphics processor's pipe
    from_outside(2, 0x40, kGraphics, 0x40);
    g = look(q);
    CHECK(g.count == 1 && is(g.events[0], 0x40, kGraphics, 7) && g.events[0].data == 0x40 && nothing(q));
    from_outside(1, 0x41, kGraphics, 0x41);                                            // nobody looks out for that one
    CHECK(nothing(q) && s.delete_event(q, 0x40, kGraphics) == 0 && s.delete_event(q, 0x40, kGraphics) == kMissing);
    from_outside(1, 0x40, kGraphics, 0x40);
    CHECK(nothing(q) && delete_queue(other) == 0);
    // a thread of the title waits for the next vertical blank, a hundred times
    g_queue = q;
    static std::atomic<int> seen;
    seen = 0;
    const uint64_t t = start(guest::function<[](X64Context&) {
        for (int i = 0; i < 100; ++i) { CHECK_EQ(wait(g_queue).count, 1); ++seen; }
    }>());
    from_outside(1, 0, kVideo, 0);
    for (int i = 1; i < 100; ++i) {
        CHECK(soon([i] { return seen >= i; }));
        from_outside(1, 0, kVideo, 0);
    }
    result_of(t);
    CHECK(seen == 100 && delete_queue(q) == 0);
}

// ------------------------------------------------------------------------------------------------ makers and takers
// Four put things on a pile, a hundred each, and say so with one event; four take whatever they find when they get it, and half of those give up all the time
// and try again. The last thing taken sets off an event that stays, for everybody.
static std::atomic<uint32_t> g_pile{0}, g_taken{0};
TEST_CASE(makers_and_takers) {
    static constexpr int32_t kThings = 1, kOver = 2;
    g_queue = new_queue();
    g_pile = g_taken = 0;
    CHECK(sce<"sceKernelAddUserEventEdge">(g_queue, kThings) == 0 && sce<"sceKernelAddUserEvent">(g_queue, kOver) == 0);
    together(guest::function<[](X64Context& c) {
        const uint32_t me = uint32_t(c.r[RDI]);
        meet();
        if (me >= 4) {
            for (int i = 0; i < 100; ++i) {
                ++g_pile;
                CHECK_EQ(sce<"sceKernelTriggerUserEvent">(g_queue, kThings, uint64_t(me)), 0);
                if (i % 16 == 0) std::this_thread::yield();
            }
        }
        for (int32_t i = 0; me < 4; ++i) {
            const Got g = wait(g_queue, 2, me & 1 ? i % 50 : 30'000'000);
            CHECK(g.error == 0 || ((me & 1) && g.error == kLate));
            if (g.error && !(me & 1)) break;                                           // an event has been lost
            bool over = false;
            for (int32_t n = 0; n < g.count; ++n) over = over || g.events[n].ident == kOver;
            if (over) break;
            for (uint32_t there = g_pile; g.count && there;) {
                if (!g_pile.compare_exchange_weak(there, there - 1)) continue;
                if (++g_taken == 400) CHECK_EQ(sce<"sceKernelTriggerUserEvent">(g_queue, kOver, kNull), 0);
                there = g_pile;
            }
        }
        ++g_done;
    }>());
    CHECK(g_taken == 400 && g_pile == 0 && delete_queue(g_queue) == 0);
}

static void everything() {
    queue_rules(); user_events(); timers(); deleted(); kevent_changes(); sockets(); files(); other_modules(); makers_and_takers();
}

TEST_MAIN_BEGIN
    add_system();
    RUN(queue_rules); RUN(user_events); RUN(timers); RUN(deleted); RUN(kevent_changes); RUN(sockets); RUN(files); RUN(other_modules); RUN(makers_and_takers);
    using namespace std::chrono;
    const auto begun = steady_clock::now();
    const auto took = [&] { return (long long)duration_cast<milliseconds>(steady_clock::now() - begun).count(); };
    int rounds = 1;
    while (rounds < 100 && took() < 20'000 && !nue_test::failures()) { everything(); ++rounds; }
    std::printf("  %d rounds, %lld ms\n", rounds, took());
TEST_MAIN_END
