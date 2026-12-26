// What Concurrency::task needs of msvcr110 against the real one: collections of chores, cancellation tokens and the threads that run them.
// The chores and what is done around them are what the title's part of ppltasks.h does.
#include "dll.hpp"
#include "thrown.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
using namespace both;

namespace {
#define CONCRT "@details@Concurrency@@"
constexpr const char *kNew = "?_NewCollection@_AsyncTaskCollection" CONCRT "SAPEAV123@PEAV_CancellationTokenState@23@@Z", *kSchedule = "?_Schedule@_TaskCollection" CONCRT "QEAAXPEAV_UnrealizedChore@23@@Z",
    *kRunAndWait = "?_RunAndWait@_TaskCollection" CONCRT "QEAA?AW4_TaskCollectionStatus@23@PEAV_UnrealizedChore@23@@Z", *kCancel = "?_Cancel@_TaskCollection" CONCRT "QEAAXXZ",
    *kScheduleTask = "?_ScheduleTask@_CurrentScheduler" CONCRT "SAXP6AXPEAX@Z0@Z", *kNewToken = "?_NewTokenState@_CancellationTokenState" CONCRT "SAPEAV123@XZ",
    *kCancelToken = "?_Cancel@_CancellationTokenState" CONCRT "QEAAXXZ", *kRegister = "?_RegisterCallback@_CancellationTokenState" CONCRT "QEAAPEAV_CancellationTokenRegistration@23@P6AXPEAX@Z0H@Z",
    *kDeregister = "?_DeregisterCallback@_CancellationTokenState" CONCRT "QEAAXPEAV_CancellationTokenRegistration@23@@Z", *kDepth = "?_GetCurrentInlineDepth@_StackGuard" CONCRT "CAAEA_KXZ",
    *kEvent = "??0event@Concurrency@@QEAA@XZ", *kEventEnd = "??1event@Concurrency@@QEAA@XZ", *kSet = "?set@event@Concurrency@@QEAAXXZ", *kWait = "?wait@event@Concurrency@@QEAA_KI@Z",
    *kOversubscribe = "?_Oversubscribe@_Context" CONCRT "SAX_N@Z";

template <class T = int32_t> T& at(void* p, size_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(p) + offset); }
int32_t word(void* p, size_t offset) { return __atomic_load_n(&at<int32_t>(p, offset), __ATOMIC_SEQ_CST); }

std::mutex g_mutex;
std::string g_story;
void say(const std::string& s) { std::lock_guard lock(g_mutex); g_story += (g_story.empty() ? "" : " ") + s; }
std::string story() { std::lock_guard lock(g_mutex); return std::exchange(g_story, {}); }
bool until(const std::function<bool()>& done) { for (int i = 0; i < 20000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); return done(); }

struct Chore {
    const uint64_t* vtable;
    uint64_t function;
    void* collection = nullptr;
    void* wrapper = nullptr;
    bool owned = true, detached = false;
    std::function<void()> body;
    int number = 0;
    bool quiet = false;
};
std::atomic<int> g_ran, g_deleted;
void run_chore(Chore* c) { ++g_ran; if (!c->quiet) say("run" + std::to_string(c->number)); if (c->body) c->body(); }
Chore* delete_chore(Chore* c, uint32_t flags) {
    ++g_deleted;
    if (!c->quiet) say("delete" + std::to_string(c->number) + (c->collection ? " still scheduled" : "") + " flags " + std::to_string(flags));
    if (c->owned) delete c;
    return c;
}
template <class S> Chore* chore(int number, std::function<void()> body = {}) {
    static const uint64_t table[2] = {S::template callback<&delete_chore>(), 0};
    auto* c = new Chore;
    c->vtable = table; c->function = S::template callback<&run_chore>(); c->number = number; c->body = std::move(body);
    return c;
}

#if defined(_WIN32)
using Second = void (*)(void*);
inline void call_second(Theirs*, void* p) { (*reinterpret_cast<Second**>(p))[1](p); }
#else
inline void call_second(Theirs*, void*) {}
#endif
inline void call_second(Ours*, void* p) { call_guest<void>(current(), (*static_cast<uint64_t**>(p))[1], p); }
template <class S> void let_go(void* p) { if (__atomic_fetch_sub(&at<int32_t>(p, 8), 1, __ATOMIC_ACQ_REL) == 1) call_second(static_cast<S*>(nullptr), p); }

template <class S> struct Tasks {                           // the inline functions of _AsyncTaskCollection and _RefCounterBase
    void* p;
    explicit Tasks(void* token = reinterpret_cast<void*>(2)) : p(S::template call<void*>(kNew, token)) {}
    void* inner() const { return static_cast<char*>(p) + 16; }
    int32_t references() const { return word(p, 8); }
    void hold() const { __atomic_fetch_add(&at<int32_t>(p, 8), 1, __ATOMIC_RELAXED); }
    void schedule(Chore* c) const { hold(); S::template call<void>(kSchedule, inner(), c); }
    int32_t run(Chore* c = nullptr) const { if (c) hold(); return S::template call<int32_t>(kRunAndWait, inner(), c); }
    void cancel() const { S::template call<void>(kCancel, inner()); }
    void release() const { let_go<S>(p); }
};
template <class S> struct Event {
    alignas(16) char bytes[0x80] = {};
    Event() { S::template call<void*>(kEvent, static_cast<void*>(bytes)); }
    ~Event() { S::template call<void>(kEventEnd, static_cast<void*>(bytes)); }
    void set() { S::template call<void>(kSet, static_cast<void*>(bytes)); }
    uint64_t wait(uint32_t ms = ~0u) { return S::template call<uint64_t>(kWait, static_cast<void*>(bytes), ms); }
};
}  // namespace

template <class S> void one_by_one(Log& log) {
    const Tasks<S> t;
    log("references %d", t.references());
    Line{log, "empty: %d", t.run()};
    t.schedule(chore<S>(1));
    Line{log, "waited: %d", t.run()};
    log("%s", story().c_str());
    CHECK(until([&] { return t.references() == 1; }));      // the last thing that a chore does, after whoever waits for it may go on
    const std::thread::id me = std::this_thread::get_id();
    bool here = false;
    Line{log, "at once: %d", t.run(chore<S>(2, [&] { here = std::this_thread::get_id() == me; }))};
    log("%s, in this thread %d, references %d", story().c_str(), here, t.references());
    Chore* mine = chore<S>(3);
    mine->owned = false;
    t.schedule(mine);
    Line{log, "waited: %d", t.run()};
    log("not the runtime's: %s, scheduled %d", story().c_str(), mine->collection != nullptr);
    t.schedule(mine);
    Line{log, "again: %d", t.run()};
    log("%s", story().c_str());
    delete mine;
    CHECK(until([&] { return t.references() == 1; }));
    t.release();
}

template <class S> void canceled(Log& log) {
    const Tasks<S> t;
    t.cancel();
    t.schedule(chore<S>(1));
    Line{log, "canceled first: %d", t.run()};
    log("%s", story().c_str());
    t.schedule(chore<S>(2));
    Line{log, "used again: %d", t.run()};
    log("%s", story().c_str());
    t.cancel();
    t.cancel();
    Line{log, "at once: %d", t.run(chore<S>(3))};
    log("%s", story().c_str());
    Line{log, "nothing left of it: %d %d", t.run(), t.run()};

    Event<S> begun, go;
    t.schedule(chore<S>(4, [&] { begun.set(); go.wait(); say("end4"); }));
    begun.wait();
    t.cancel();                                             // what has begun goes on to its end
    go.set();
    Line{log, "while it ran: %d", t.run()};
    log("%s", story().c_str());
    CHECK(until([&] { return t.references() == 1; }));
    t.release();
}

template <class S> void twice(Log& log) {
    const Tasks<S> t, other;
    Event<S> go;
    Chore* c = chore<S>(1, [&] { go.wait(); });
    t.schedule(c);
    for (const auto* where : {&t, &other}) log("scheduled again: %s", thrown([&] { S::template call<void>(kSchedule, where->inner(), c); }).c_str());
    go.set();
    Line{log, "goes on: %d, the other %d", t.run(), other.run()};
    log("%s", story().c_str());
    CHECK(until([&] { return t.references() == 1; }));
    t.release();
    other.release();
}

// Hundreds at the same time, and tasks that wait for others that have not begun: more than there are processors.
template <class S> void many(Log& log) {
    g_ran = g_deleted = 0;
    std::vector<Tasks<S>> all;
    for (int i = 0; i < 300; ++i) {
        all.emplace_back();
        for (int k = 0; k < 5; ++k) { Chore* c = chore<S>(i); c->quiet = true; all.back().schedule(c); }
    }
    int completed = 0;
    for (const auto& t : all) completed += t.run() == 1;
    log("completed %d, run %d, deleted %d", completed, g_ran.load(), g_deleted.load());
    for (const auto& t : all) { CHECK(until([&] { return t.references() == 1; })); t.release(); }

    constexpr int kWaiting = 40;
    const Tasks<S> waiting;
    Event<S> go;
    std::atomic<int> in{0}, out{0};
    for (int i = 0; i < kWaiting; ++i) { Chore* c = chore<S>(i, [&] { ++in; go.wait(); ++out; }); c->quiet = true; waiting.schedule(c); }
    log("all of them wait: %d", until([&] { return in == kWaiting; }));
    const Tasks<S> last;
    Chore* opens = chore<S>(0, [&] { go.set(); });
    opens->quiet = true;
    last.schedule(opens);
    Line{log, "%d %d, %d came out", waiting.run(), last.run(), out.load()};

    // Each one starts the next and waits for it
    std::atomic<int> deepest{0};
    std::function<void(int)> down = [&](int level) {
        deepest = std::max(deepest.load(), level);
        if (level == 30) return;
        const Tasks<S> t;
        Chore* c = chore<S>(0, [&down, level] { down(level + 1); });
        c->quiet = true;
        t.schedule(c);
        CHECK_EQ(t.run(), 1);
        CHECK(until([&] { return t.references() == 1; }));
        t.release();
    };
    down(0);
    log("%d levels", deepest.load());
    for (const auto* t : {&waiting, &last}) { CHECK(until([&] { return t->references() == 1; })); t->release(); }
}

std::atomic<int> g_functions;
void add_to(void* data) { static_cast<std::atomic<int>*>(data)->fetch_add(1); ++g_functions; }
template <class S> void functions(Log& log) {
    g_functions = 0;
    std::atomic<int> sum{0};
    for (int i = 0; i < 100; ++i) S::template call<void>(kScheduleTask, S::template callback<&add_to>(), static_cast<void*>(&sum));
    log("%d", until([&] { return g_functions == 100; }));
    log("%d", sum.load());
    log("depth %d", int(*S::template call<uint64_t*>(kDepth)));
    std::atomic<int> depth{-1};
    const Tasks<S> t;
    uint64_t& mine = *S::template call<uint64_t*>(kDepth);
    ++mine;
    t.run(chore<S>(1, [&] { depth = int(*S::template call<uint64_t*>(kDepth)); }));
    --mine;
    log("depth of a chore run here %d", depth.load());
    Event<S> done;
    t.schedule(chore<S>(2, [&] { depth = int(*S::template call<uint64_t*>(kDepth)); S::template call<void>(kOversubscribe, true); S::template call<void>(kOversubscribe, false); done.set(); }));
    done.wait();
    log("and in another thread %d", depth.load());
    t.run();
    story();
    CHECK(until([&] { return t.references() == 1; }));
    t.release();
}

struct Heard { int number; std::function<void()> body; std::thread::id thread; };
void heard(void* p) { auto* h = static_cast<Heard*>(p); h->thread = std::this_thread::get_id(); say("call" + std::to_string(h->number)); if (h->body) h->body(); }
template <class S> void tokens(Log& log) {
    const auto add = [](void* token, Heard& h, int32_t references = 1) { return S::template call<void*>(kRegister, token, S::template callback<&heard>(), static_cast<void*>(&h), references); };
    const auto remove = [](void* token, void* r) { S::template call<void>(kDeregister, token, r); };
    const auto cancel = [](void* token) { S::template call<void>(kCancelToken, token); };
    void* const token = S::template call<void*>(kNewToken);
    log("token: references %d, canceled %d", word(token, 8), word(token, 0x10));
    Heard one{1, {}, {}}, two{2, {}, {}}, three{3, {}, {}}, four{4, {}, {}}, five{5, {}, {}};
    void *r1 = add(token, one), *r2 = add(token, two), *r3 = add(token, three, 2);
    log("registered: references %d %d %d, state %d, its token %d", word(r1, 8), word(r2, 8), word(r3, 8), word(r1, 0x10), at<void*>(r1, 0x20) == token);
    remove(token, r2);
    log("removed: references %d, state %d", word(r2, 8), word(r2, 0x10));
    let_go<S>(r2);
    int32_t during = -1, state = -1;
    void* r4 = nullptr;
    four.body = [&] { during = word(token, 0x10); state = word(r4, 0x10); remove(token, r4); say("removed itself"); };
    r4 = add(token, four);
    cancel(token);
    log("%s", story().c_str());
    log("in the thread that cancels %d, canceled %d then %d, being called: a thread's number %d", one.thread == std::this_thread::get_id(), during, word(token, 0x10), state > 3 && state % 4 == 0);
    log("called: references %d %d %d, state %d %d", word(r1, 8), word(r3, 8), word(r4, 8), word(r1, 0x10), word(r4, 0x10));
    cancel(token);
    void* const r5 = add(token, five);
    log("too late, at once: %s, references %d, state %d", story().c_str(), word(r5, 8), word(r5, 0x10));
    for (void* r : {r1, r3, r4, r5}) { remove(token, r); let_go<S>(r); }
    log("references %d", word(r3, 8));
    let_go<S>(r3);
    log("token: references %d", word(token, 8));
    let_go<S>(token);

    // The token goes first: its callbacks are never called
    void* const gone = S::template call<void*>(kNewToken);
    void* const left = add(gone, one);
    let_go<S>(gone);
    log("without a token: references %d, state %d, '%s'", word(left, 8), word(left, 0x10), story().c_str());
    let_go<S>(left);

    // Removing one that is being called waits for its end
    void* const slow = S::template call<void*>(kNewToken);
    Event<S> inside;
    Heard long_one{6, [&] { inside.set(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); say("end6"); }, {}};
    void* const r6 = add(slow, long_one);
    const Tasks<S> t;
    Chore* c = chore<S>(0, [&] { cancel(slow); });
    c->quiet = true;
    t.schedule(c);
    inside.wait();
    remove(slow, r6);
    say("removed");
    log("%s", story().c_str());
    t.run();
    let_go<S>(r6);

    // A collection with a token holds it and stops with it
    const Tasks<S> tied(slow);
    log("held: %d", word(slow, 8));
    tied.schedule(chore<S>(7));
    Line{log, "canceled by its token: %d", tied.run()};
    log("%s", story().c_str());
    CHECK(until([&] { return tied.references() == 1; }));
    tied.release();
    log("let go: %d", word(slow, 8));
    let_go<S>(slow);
    CHECK(until([&] { return t.references() == 1; }));
    t.release();
}

// A task that ends its own thread: the rest go on in others.
std::atomic<int> g_left, g_stayed;
void leave(void*) { ++g_left; call_guest<void>(current(), resolve_import("kernelx.dll", "ExitThread", 0), 0u); }
void stay(void*) { ++g_stayed; }
void leaving() {
    for (int i = 0; i < 40; ++i) Ours::call<void>(kScheduleTask, Ours::callback<&leave>(), static_cast<void*>(nullptr));
    for (int i = 0; i < 40; ++i) Ours::call<void>(kScheduleTask, Ours::callback<&stay>(), static_cast<void*>(nullptr));
    CHECK(until([] { return g_left == 40 && g_stayed == 40; }));
}

int main() {
    if (!open_library("msvcr110.dll")) { std::printf("skipped: this Windows has no msvcr110.dll\n"); return 77; }
    configure({});
    leaving();                                              // before the next line, which reads every exception as if it had a text
    catch_throws();
    COMPARE_DLL(one_by_one);
    COMPARE_DLL(twice);
    COMPARE_DLL(canceled);
    COMPARE_DLL(many);
    COMPARE_DLL(functions);
    COMPARE_DLL(tokens);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    std::fflush(stdout);
    std::_Exit(nue_test::failures() ? 1 : 0);
}
