// Threads, fibers, waits, locks and completion ports against the real Windows.
#include "both.hpp"
using namespace both;

template <class S> void events(Log& log) {
    const uint64_t a = S::CreateEventW(nullptr, 0, 1, nullptr), m = S::CreateEventExW(nullptr, nullptr, 1, 0x1F0003);
    Line{log, "auto %u %u", (unsigned)S::WaitForSingleObject(a, 0), (unsigned)S::WaitForSingleObject(a, 0)};
    Line{log, "manual %u", (unsigned)S::WaitForSingleObject(m, 1)};
    S::SetEvent(m);
    Line{log, "set %u %u", (unsigned)S::WaitForSingleObject(m, 0), (unsigned)S::WaitForSingleObject(m, 0)};
    const uint64_t both_[2] = {a, m};
    Line{log, "any %u", (unsigned)S::WaitForMultipleObjects(2, both_, 0, 0)};
    Line{log, "all %u", (unsigned)S::WaitForMultipleObjects(2, both_, 1, 5)};
    S::SetEvent(a);
    Line{log, "all %u, then auto %u", (unsigned)S::WaitForMultipleObjects(2, both_, 1, 5), (unsigned)S::WaitForSingleObject(a, 0)};
    const uint64_t twice[2] = {m, m};
    Line{log, "same twice, all %x error %u", (unsigned)S::WaitForMultipleObjects(2, twice, 1, 0), (unsigned)S::GetLastError()};
    Line{log, "same twice, any %x", (unsigned)S::WaitForMultipleObjects(2, twice, 0, 0)};
    Line{log, "none %x error %u", (unsigned)S::WaitForMultipleObjects(0, twice, 0, 0), (unsigned)S::GetLastError()};
    S::ResetEvent(m);
    Line{log, "reset %u", (unsigned)S::WaitForSingleObject(m, 0)};
    Line{log, "close %u %u", (unsigned)S::CloseHandle(a), (unsigned)S::CloseHandle(m)};
    Line{log, "bad wait %x error %u", (unsigned)S::WaitForSingleObject(uint64_t(0x7FFFFFF0), 0), (unsigned)S::GetLastError()};
    Line{log, "bad set %u", failed<S>(S::SetEvent(uint64_t(0x7FFFFFF0)))};
    const std::u16string name = u"nue_xone_test_" + layer::utf16(std::to_string(::GetCurrentProcessId()));
    const uint64_t first = S::CreateEventW(nullptr, 1, 0, name.c_str());
    Line{log, "new name error %u", (unsigned)S::GetLastError()};
    const uint64_t second = S::CreateEventW(nullptr, 0, 1, name.c_str());
    Line{log, "same name error %u, own handle %d", (unsigned)S::GetLastError(), first != second};
    S::SetEvent(second);
    Line{log, "one object %u %u", (unsigned)S::WaitForSingleObject(first, 0), (unsigned)S::WaitForSingleObject(first, 0)};
    Line{log, "another kind %d error %u", S::CreateMutexW(nullptr, 0, name.c_str()) != 0, (unsigned)S::GetLastError()};
    S::CloseHandle(first); S::CloseHandle(second);
    const uint64_t third = S::CreateEventW(nullptr, 1, 0, name.c_str());
    Line{log, "gone and new: error %u, state %u", (unsigned)S::GetLastError(), (unsigned)S::WaitForSingleObject(third, 0)};
    S::CloseHandle(third);
}

template <class S> void mutexes_and_semaphores(Log& log) {
    static uint64_t m;
    m = S::CreateMutexW(nullptr, 1, nullptr);
    Line{log, "again %u, release %u %u %u", (unsigned)S::WaitForSingleObject(m, 0), failed<S>(S::ReleaseMutex(m)), failed<S>(S::ReleaseMutex(m)), failed<S>(S::ReleaseMutex(m))};
    Script other{[](void*) -> uint32_t { S::WaitForSingleObject(m, INFINITE); S::WaitForSingleObject(m, INFINITE); return 7; }, nullptr};
    uint64_t t = S::thread(&other);
    Line{log, "thread %u", (unsigned)S::WaitForSingleObject(t, INFINITE)};
    uint32_t code = 0;
    S::GetExitCodeThread(t, &code);
    Line{log, "code %u", code};
    S::CloseHandle(t);
    Line{log, "abandoned %x then %x", (unsigned)S::WaitForSingleObject(m, 0), (unsigned)S::WaitForSingleObject(m, 0)};
    Line{log, "release %u %u %u", failed<S>(S::ReleaseMutex(m)), failed<S>(S::ReleaseMutex(m)), failed<S>(S::ReleaseMutex(m))};
    Script foreign{[](void*) -> uint32_t { return failed<S>(S::ReleaseMutex(m)); }, nullptr};
    S::WaitForSingleObject(m, 0);
    t = S::thread(&foreign);
    S::WaitForSingleObject(t, INFINITE);
    S::GetExitCodeThread(t, &code);
    Line{log, "not the owner %u", code};
    S::CloseHandle(t); S::CloseHandle(m);

    const uint64_t s = S::CreateSemaphoreExW(nullptr, 1, 3, nullptr, 0, 0x1F0003);
    int32_t before = -1;
    Line{log, "take %u %u", (unsigned)S::WaitForSingleObject(s, 0), (unsigned)S::WaitForSingleObject(s, 0)};
    Line{log, "release 2: %u, before %d", failed<S>(S::ReleaseSemaphore(s, 2, &before)), before};
    Line{log, "release 2: %u", failed<S>(S::ReleaseSemaphore(s, 2, &before))};
    Line{log, "release 0: %u", failed<S>(S::ReleaseSemaphore(s, 0, &before))};
    Line{log, "release 1: %u, before %d", failed<S>(S::ReleaseSemaphore(s, 1, &before)), before};
    Line{log, "bad: %d error %u", S::CreateSemaphoreExW(nullptr, 4, 3, nullptr, 0, 0x1F0003) != 0, (unsigned)S::GetLastError()};
    S::CloseHandle(s);
}

template <class S> void threads(Log& log) {
    static uint64_t go;
    static uint32_t tls, seen_id;
    go = S::CreateEventW(nullptr, 1, 0, nullptr);
    tls = uint32_t(S::TlsAlloc());
    S::TlsSetValue(tls, 1234);
    Script body{[](void* p) -> uint32_t {
        const uint64_t mine = S::TlsGetValue(tls);
        S::TlsSetValue(tls, 5);
        seen_id = uint32_t(S::GetCurrentThreadId());
        S::WaitForSingleObject(go, INFINITE);
        if (p) S::ExitThread(77);
        return uint32_t(100 + mine);
    }, nullptr};
    uint32_t id = 0, code = 0;
    uint64_t t = S::thread(&body, 4 /* CREATE_SUSPENDED */, &id);
    Line{log, "suspended %u", (unsigned)S::WaitForSingleObject(t, 30)};
    Line{log, "suspend %u resume %u %u", (unsigned)S::SuspendThread(t), (unsigned)S::ResumeThread(t), (unsigned)S::ResumeThread(t)};
    S::GetExitCodeThread(t, &code);
    Line{log, "running %u %u", code, (unsigned)S::WaitForSingleObject(t, 30)};
    Line{log, "priority %d", (int)S::GetThreadPriority(t)};
    Line{log, "set %u, %d", failed<S>(S::SetThreadPriority(t, 1)), (int)S::GetThreadPriority(t)};
    Line{log, "set 9: %u", failed<S>(S::SetThreadPriority(t, 9))};
    Line{log, "idle %u, %d", failed<S>(S::SetThreadPriority(t, -15)), (int)S::GetThreadPriority(t)};
    S::SetEvent(go);
    Line{log, "end %u", (unsigned)S::WaitForSingleObject(t, INFINITE)};
    S::GetExitCodeThread(t, &code);
    Line{log, "code %u, id %d %d", code, id == seen_id, S::GetThreadId(t) == id};
    Line{log, "resume a finished one %u", (unsigned)S::ResumeThread(t)};
    S::CloseHandle(t);
    body.argument = &body;
    t = S::thread(&body, 0, &id);
    S::WaitForSingleObject(t, INFINITE);
    S::GetExitCodeThread(t, &code);
    Line{log, "ExitThread %u", code};
    uint64_t created = 0, ended = 0, kernel = 0, user = 0;
    Line{log, "times %u, %d", failed<S>(S::GetThreadTimes(t, &created, &ended, &kernel, &user)), ended >= created && created > 116444736000000000ull};
    S::CloseHandle(t);
    Line{log, "tls %u %u", (unsigned)S::TlsGetValue(tls), failed<S>(S::TlsFree(tls))};
    Line{log, "tls bad %u %u", (unsigned)S::TlsGetValue(5000), (unsigned)S::GetLastError()};
    Line{log, "current %u", (unsigned)S::WaitForSingleObject(S::GetCurrentThread(), 0)};
    Line{log, "affinity %d error %u", S::SetThreadAffinityMask(S::GetCurrentThread(), 0) != 0, (unsigned)S::GetLastError()};
    S::CloseHandle(go);
}

template <class S> void fibers(Log& log) {
    static uint64_t main_fiber, one, two;
    static std::string order;
    order.clear();
    Script end_script{[](void*) -> uint32_t {               // on a thread of its own, which a fiber ends
        main_fiber = S::ConvertThreadToFiber(11);
        order += main_fiber ? "a" : "?";
        order += S::ConvertThreadToFiber(0) ? "?" : std::to_string(S::GetLastError());
        static Script first{[](void*) -> uint32_t { for (int i = 0; i < 2; ++i) { order += "1"; S::SwitchToFiber(two); } S::ExitThread(42); return 0; }, nullptr};
        static Script second{[](void*) -> uint32_t { for (;;) { order += "2"; S::SwitchToFiber(order.size() < 9 ? one : main_fiber); } }, nullptr};
        one = S::fiber(&first);
        two = S::fiber(&second);
        S::SwitchToFiber(two);
        order += "m";
        S::DeleteFiber(two);
        S::SwitchToFiber(one);
        return 1;
    }, nullptr};
    const uint64_t t = S::thread(&end_script);
    Line{log, "wait %u", (unsigned)S::WaitForSingleObject(t, 5000)};
    uint32_t code = 0;
    S::GetExitCodeThread(t, &code);
    Line{log, "order %s code %u", order.c_str(), code};
    S::CloseHandle(t);
    Line{log, "back %u", failed<S>(S::ConvertFiberToThread())};
    Line{log, "fiber %d thread %u", S::ConvertThreadToFiber(0) != 0, failed<S>(S::ConvertFiberToThread())};
}

template <class S> void locks(Log& log) {
    static layer::CriticalSection cs;
    static layer::SrwLock srw;
    static layer::ConditionVariable cv;
    static int shared, stage;
    S::InitializeCriticalSectionAndSpinCount(&cs, 4000);
    shared = stage = 0;
    S::EnterCriticalSection(&cs);
    Line{log, "recursive %u, count %d", (unsigned)S::TryEnterCriticalSection(&cs) & 1, cs.recursion};
    Script attempt{[](void*) -> uint32_t { return uint32_t(S::TryEnterCriticalSection(&cs)); }, nullptr};
    uint64_t t = S::thread(&attempt);
    uint32_t code = 9;
    S::WaitForSingleObject(t, INFINITE); S::GetExitCodeThread(t, &code); S::CloseHandle(t);
    Line{log, "from another thread %u", code};
    S::LeaveCriticalSection(&cs); S::LeaveCriticalSection(&cs);
    Line{log, "free: count %d owner %llu", cs.recursion, (unsigned long long)cs.owner};
    Script add{[](void*) -> uint32_t { for (int i = 0; i < 20000; ++i) { S::EnterCriticalSection(&cs); ++shared; S::LeaveCriticalSection(&cs); } return 0; }, nullptr};
    uint64_t four[4];
    for (auto& h : four) h = S::thread(&add);
    S::WaitForMultipleObjects(4, four, 1, INFINITE);
    for (auto& h : four) S::CloseHandle(h);
    Line{log, "sum %d", shared};

    S::InitializeSRWLock(&srw);
    S::AcquireSRWLockShared(&srw);
    Line{log, "shared twice %u exclusive %u", (unsigned)S::TryAcquireSRWLockShared(&srw) & 1, (unsigned)S::TryAcquireSRWLockExclusive(&srw) & 1};
    S::ReleaseSRWLockShared(&srw); S::ReleaseSRWLockShared(&srw);
    Line{log, "exclusive %u, shared %u", (unsigned)S::TryAcquireSRWLockExclusive(&srw) & 1, (unsigned)S::TryAcquireSRWLockShared(&srw) & 1};
    S::ReleaseSRWLockExclusive(&srw);
    shared = 0;
    Script rw{[](void*) -> uint32_t { uint32_t bad = 0; for (int i = 0; i < 20000; ++i) { if (i % 4) { S::AcquireSRWLockShared(&srw); bad |= shared & 1; S::ReleaseSRWLockShared(&srw); } else { S::AcquireSRWLockExclusive(&srw); ++shared; ++shared; S::ReleaseSRWLockExclusive(&srw); } } return bad; }, nullptr};
    for (auto& h : four) h = S::thread(&rw);
    S::WaitForMultipleObjects(4, four, 1, INFINITE);
    uint32_t bad = 0;
    for (auto& h : four) { S::GetExitCodeThread(h, &code); bad |= code; S::CloseHandle(h); }
    Line{log, "readers and writers %d, torn %u", shared, bad};

    S::InitializeConditionVariable(&cv);
    S::EnterCriticalSection(&cs);
    Line{log, "timeout %u, count %d", failed<S>(S::SleepConditionVariableCS(&cv, &cs, 10)), cs.recursion};
    Script signal{[](void*) -> uint32_t { S::EnterCriticalSection(&cs); stage = 1; S::LeaveCriticalSection(&cs); S::WakeAllConditionVariable(&cv); return 0; }, nullptr};
    t = S::thread(&signal);
    while (!stage) S::SleepConditionVariableCS(&cv, &cs, INFINITE);
    Line{log, "woken %d", stage};
    S::LeaveCriticalSection(&cs);
    S::WaitForSingleObject(t, INFINITE); S::CloseHandle(t);
    S::DeleteCriticalSection(&cs);
}

template <class S> void ports(Log& log) {
    static uint64_t port;
    port = S::CreateIoCompletionPort(~0ull, 0, 0, 0);
    uint32_t bytes = 9; uint64_t key = 9; void* o = &key;
    uint64_t r = S::GetQueuedCompletionStatus(port, &bytes, &key, &o, 5);
    Line{log, "empty %u, overlapped %d", failed<S>(r), o != nullptr};
    for (int i = 0; i < 3; ++i) S::PostQueuedCompletionStatus(port, i, 100 + i, uint64_t(0x1000 * i));
    for (int i = 0; i < 3; ++i) { r = S::GetQueuedCompletionStatus(port, &bytes, &key, &o, INFINITE); Line{log, "%u %u %llu %llx", failed<S>(r), bytes, (unsigned long long)key, (unsigned long long)uint64_t(o)}; }
    Script waiter{[](void*) -> uint32_t { uint32_t n; uint64_t k; void* p; return uint32_t(S::GetQueuedCompletionStatus(port, &n, &k, &p, INFINITE)) ? uint32_t(k) : 1000 + uint32_t(S::GetLastError()); }, nullptr};
    uint64_t t = S::thread(&waiter);
    S::Sleep(20);
    S::PostQueuedCompletionStatus(port, 0, 55, nullptr);
    uint32_t code = 0;
    S::WaitForSingleObject(t, INFINITE); S::GetExitCodeThread(t, &code); S::CloseHandle(t);
    Line{log, "woken with %u", code};
    t = S::thread(&waiter);
    S::Sleep(50);
    S::CloseHandle(port);
    S::WaitForSingleObject(t, INFINITE); S::GetExitCodeThread(t, &code); S::CloseHandle(t);
    Line{log, "closed while waiting %u", code};
    Line{log, "bad %d error %u", S::CreateIoCompletionPort(uint64_t(0x7FFFFFF0), 0, 0, 0) != 0, (unsigned)S::GetLastError()};
}

// Not compared: the layer under load. Every handle and thread must be gone at the end.
TEST_CASE(stress) {
    const uint32_t before = layer::handle_count();
    static uint64_t ping, pong;
    ping = layer::CreateEventW(nullptr, 0, 0, nullptr);
    pong = layer::CreateEventW(nullptr, 0, 0, nullptr);
    static Script echo{[](void*) -> uint32_t { for (int i = 0; i < 20000; ++i) { layer::WaitForSingleObject(ping, layer::kInfinite); layer::SetEvent(pong); } return 0; }, nullptr};
    const uint64_t t = Layer::thread(&echo);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20000; ++i) { layer::SetEvent(ping); layer::WaitForSingleObject(pong, layer::kInfinite); }
    std::printf("  a turn of two events: %.2f us\n", std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 20000);
    CHECK_EQ(layer::WaitForSingleObject(t, 5000), 0u);
    layer::CloseHandle(t);
    static Script quick{[](void*) -> uint32_t { return 3; }, nullptr};
    for (int i = 0; i < 20; ++i) {
        uint64_t list[16];
        for (auto& h : list) h = Layer::thread(&quick);
        CHECK_EQ(layer::WaitForMultipleObjects(16, list, 1, 10000), 0u);
        for (auto& h : list) layer::CloseHandle(h);
    }
    layer::CloseHandle(ping); layer::CloseHandle(pong);
    CHECK_EQ(layer::handle_count(), before);
}

// Not compared: a thread that waits by yielding rests after a while, one that works between two yields does not, and one that rests can be suspended.
TEST_CASE(yielding) {
    static std::atomic<bool> stop;
    static std::atomic<uint32_t> turns;
    static Script loop{[](void*) -> uint32_t { while (!stop.load()) { layer::SwitchToThread(); ++turns; } return 0; }, nullptr};
    static Script sleep_loop{[](void*) -> uint32_t { while (!stop.load()) { layer::Sleep(0); ++turns; } return 0; }, nullptr};
    const auto settled = [] { layer::Sleep(100); const uint32_t now = turns.load(); layer::Sleep(100); return turns.load() == now; };
    for (Script* s : {&loop, &sleep_loop}) {
        stop = false; turns = 0;
        const uint64_t t = Layer::thread(s);
        const int64_t start = nue_time_ns();
        layer::Sleep(400);
        uint64_t created, ended, kernel, user;
        CHECK(layer::GetThreadTimes(t, &created, &ended, &kernel, &user) != 0);
        const double wall = double(nue_time_ns() - start), used = double(kernel + user) * 100;
        std::printf("  yielding for %.0f ms: %u turns, %.1f ms of processor time\n", wall / 1e6, turns.load(), used / 1e6);
        CHECK(turns.load() > 10);
        CHECK(used < wall / 2);
        CHECK_EQ(layer::SuspendThread(t), 0u);
        CHECK(settled());
        CHECK_EQ(layer::ResumeThread(t), 1u);
        CHECK(!settled());
        stop = true;
        CHECK_EQ(layer::WaitForSingleObject(t, 5000), 0u);
        layer::CloseHandle(t);
    }
    int64_t least = INT64_MAX;                              // of a yield after 0.3 ms of work: the others may wait for the machine, a nap would be in all of them
    for (int i = 0; i < 100; ++i) {
        for (const int64_t until = nue_time_ns() + 300'000; nue_time_ns() < until;) {}
        const int64_t before = nue_time_ns();
        layer::SwitchToThread();
        least = std::min(least, nue_time_ns() - before);
    }
    std::printf("  a yield between work: %.2f us\n", least / 1e3);
    CHECK(least < 100'000);
}

TEST_MAIN_BEGIN
    COMPARE(events);
    COMPARE(mutexes_and_semaphores);
    COMPARE(threads);
    COMPARE(fibers);
    COMPARE(locks);
    COMPARE(ports);
    RUN(stress);
    RUN(yielding);
TEST_MAIN_END
