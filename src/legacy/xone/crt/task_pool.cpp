#include "crt/task_pool.hpp"
#include "kernel/api.hpp"
#include "nue_legacy/xone/system.hpp"

#include "nue/core.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>

namespace nue::legacy::xone::crt::pool {
namespace {

struct Pool {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Task> work;
    uint32_t threads = 0, idle = 0;
    int32_t running = 0;                                    // tasks begun, without those that wait
    int32_t limit = int32_t(std::max(configuration().processors, 2u));
};
Pool& pool() { static auto* p = new Pool; return *p; }      // the threads live as long as the process

struct Mine { bool worker = false; int32_t oversubscribed = 0; };
#if defined(__clang__) || defined(__GNUC__)
__attribute__((noinline))                                   // a fiber may go on in another thread
#endif
Mine& mine() { thread_local Mine m; return m; }

void serve(Pool& p, std::unique_lock<std::mutex>& lock);
void worker(X64Context& c, void*) {
    Pool& p = pool();
    mine().worker = true;
    std::unique_lock lock(p.mutex);
    struct Leaves { Pool& p; std::unique_lock<std::mutex>& lock; ~Leaves() { if (!lock.owns_lock()) lock.lock(); --p.threads; serve(p, lock); } } leaves{p, lock};   // a task called ExitThread
    for (;;) {
        ++p.idle;
        p.wake.wait(lock, [&] { return !p.work.empty() && p.running < p.limit; });
        --p.idle;
        const Task t = p.work.front();
        p.work.pop_front();
        ++p.running;
        lock.unlock();
        struct Ends { Pool& p; std::unique_lock<std::mutex>& lock; ~Ends() { lock.lock(); p.running += std::exchange(mine().oversubscribed, 0) - 1; } } ends{p, lock};
        t.run(c, t.owner, t.data);
    }
}

// Somebody has to take what is waiting: one that sleeps, or a new one. Called with the lock, which it lets go.
void serve(Pool& p, std::unique_lock<std::mutex>& lock) {
    if (p.work.empty() || p.running >= p.limit) return;
    if (p.work.size() <= p.idle) { p.wake.notify_one(); return; }
    ++p.threads;
    lock.unlock();
    if (const kernel::Handle h = kernel::CreateThread(nullptr, 0, host<&worker>("worker of the Concurrency Runtime"), 0, 0, nullptr)) { kernel::CloseHandle(h); return; }
    lock.lock();
    if (!--p.threads) fatal("xone: no memory for a thread of the Concurrency Runtime");
    NUE_LOGW("xone", "Concurrency Runtime: no memory for another thread, %u go on", p.threads);
}
void change_running(int32_t by) {
    Pool& p = pool();
    std::unique_lock lock(p.mutex);
    p.running += by;
    if (by < 0) serve(p, lock);
}

}  // namespace

void post(void (*run)(X64Context&, void*, void*), void* owner, void* data) {
    Pool& p = pool();
    const uint32_t thread = kernel::GetCurrentThreadId();
    std::unique_lock lock(p.mutex);
    p.work.push_back({run, owner, data, thread});
    serve(p, lock);
}

bool take_back(const void* owner, Task& out) {
    Pool& p = pool();
    const uint32_t thread = kernel::GetCurrentThreadId();
    std::lock_guard lock(p.mutex);
    const auto it = std::find_if(p.work.rbegin(), p.work.rend(), [&](const Task& t) { return t.owner == owner && t.thread == thread; });
    if (it == p.work.rend()) return false;
    out = *it;
    p.work.erase(std::next(it).base());
    return true;
}

Waiting::Waiting() : counted_(mine().worker) { if (counted_) change_running(-1); }
Waiting::~Waiting() { if (counted_) change_running(1); }

void oversubscribe(bool begin) {
    Mine& m = mine();
    if (!m.worker || (!begin && !m.oversubscribed)) return;
    m.oversubscribed += begin ? 1 : -1;
    change_running(begin ? -1 : 1);
}

}  // namespace nue::legacy::xone::crt::pool
