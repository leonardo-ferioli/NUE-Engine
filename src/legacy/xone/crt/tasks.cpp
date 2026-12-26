// What Concurrency::task needs of msvcr110. The rest of a task is the title's: ppltasks.h makes the chores, keeps their results and exceptions, and starts what
// comes after. An exception that leaves a chore is not kept: from _RunAndWait it goes on to the caller, and in a thread of the pool nobody catches it.
#include "crt/cancellation.hpp"
#include "crt/crt.hpp"
#include "crt/task_pool.hpp"
#include "cxx/std_exceptions.hpp"
#include "kernel/address_wait.hpp"

#include <cstddef>
#include <iterator>
#include <new>

namespace nue::legacy::xone::crt {
namespace {

struct Collection;
struct Chore {                                              // _UnrealizedChore: the title makes it, with fields of its own after these
    const uint64_t* vtable;                                 // destructor
    uint64_t function;                                      // void (Chore*)
    Collection* collection;                                 // while it is scheduled
    uint64_t unused;
    bool owned;                                             // the runtime deletes it
    bool detached;
};
static_assert(offsetof(Chore, collection) == 16 && offsetof(Chore, owned) == 32);

struct Collection {                                         // _TaskCollection
    std::atomic<int32_t> left{0};                           // chores that have not ended
    std::atomic<bool> canceled{false};
    TokenState* token = nullptr;
    void (*ended)(X64Context& c, void* context) = nullptr;  // after each chore; the collection may not be there afterwards
    void* context = nullptr;
    bool stopped() const { return canceled.load(std::memory_order_acquire) || is_canceled(token); }
};
struct AsyncCollection {                                    // _AsyncTaskCollection. The title takes a reference for each chore; it goes when the chore ends
    const uint64_t* vtable;                                 // destructor, _Destroy
    std::atomic<int32_t> references{1};
    int32_t unused = 0;
    Collection tasks;
};
static_assert(offsetof(AsyncCollection, references) == 8 && offsetof(AsyncCollection, tasks) == 16);
enum Status : int32_t { kNotComplete, kCompleted, kCanceled };

void run(X64Context& c, void* owner, void* data) {          // or not, when the collection was canceled first: the chore ends all the same
    auto* const tasks = static_cast<Collection*>(owner);
    auto* const chore = static_cast<Chore*>(data);
    struct Ends {
        X64Context& c; Collection* tasks; Chore* chore;
        ~Ends() noexcept(false) {
            chore->collection = nullptr;
            if (chore->owned) call_guest<void>(c, chore->vtable[0], chore, uint32_t(1));
            const auto ended = tasks->ended;
            void* const context = tasks->context;
            if (tasks->left.fetch_sub(1, std::memory_order_acq_rel) == 1) kernel::wake_all(tasks->left);
            if (ended) ended(c, context);
        }
    } ends{c, tasks, chore};
    if (!tasks->stopped()) call_guest<void>(c, chore->function, chore);
}

void schedule(X64Context& c, Collection* tasks, Chore* chore) {
    if (chore->collection) cxx::raise(c, cxx::Std::invalid_multiple_scheduling, nullptr);
    chore->collection = tasks;
    tasks->left.fetch_add(1, std::memory_order_relaxed);
    pool::post(&run, tasks, chore);
}

int32_t run_and_wait(X64Context& c, Collection* tasks, Chore* chore) {
    if (chore) { tasks->left.fetch_add(1, std::memory_order_relaxed); run(c, tasks, chore); }
    for (pool::Task t; pool::take_back(tasks, t);) t.run(c, t.owner, t.data);                    // what this thread left and nobody has begun: here, the last first
    if (int32_t left = tasks->left.load(std::memory_order_acquire)) {
        const pool::Waiting waiting;
        do kernel::wait_address(tasks->left, left); while ((left = tasks->left.load(std::memory_order_acquire)) != 0);
    }
    const bool canceled = tasks->canceled.exchange(false, std::memory_order_acq_rel);            // it may be used again
    return canceled || is_canceled(tasks->token) ? kCanceled : kCompleted;
}
void cancel(Collection* tasks) { tasks->canceled.store(true, std::memory_order_release); }

AsyncCollection* async_destructor(X64Context& c, AsyncCollection* a, uint32_t flags) {
    let_go(c, a->tasks.token);
    if (flags & 1) release(a);
    return a;
}
void async_destroy(X64Context& c, AsyncCollection* a) { async_destructor(c, a, 1); }
AsyncCollection* async_new(TokenState* token) {
    static const uint64_t* table = cxx::functions(cxx::locator({{".?AV_AsyncTaskCollection@details@Concurrency@@", 0}, {".?AV_RefCounterBase@details@Concurrency@@", 0}}),
                                                  {host<&async_destructor>("~_AsyncTaskCollection"), host<&async_destroy>("_AsyncTaskCollection::_Destroy")});
    void* p = allocate(sizeof(AsyncCollection));
    if (!p) return nullptr;
    auto* a = new (p) AsyncCollection;
    a->vtable = table;
    a->tasks.token = token;
    a->tasks.context = a;
    a->tasks.ended = [](X64Context& c, void* p) { auto* a = static_cast<AsyncCollection*>(p); if (a->references.fetch_sub(1, std::memory_order_acq_rel) == 1) async_destroy(c, a); };
    hold(token);
    return a;
}

void schedule_function(uint64_t function, void* data) {
    pool::post([](X64Context& c, void* function, void* data) { call_guest<void>(c, function, data); }, reinterpret_cast<void*>(function), data);
}
void unobserved() { fatal("xone: a Concurrency::task ended with an exception that the title never looked at: the runtime ends the program"); }

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
#define TASKS(name) "@_TaskCollection@details@Concurrency@@" name
const Export kExports[] = {
    E1("?_NewCollection@_AsyncTaskCollection@details@Concurrency@@SAPEAV123@PEAV_CancellationTokenState@23@@Z", async_new), E1("?_Schedule" TASKS("QEAAXPEAV_UnrealizedChore@23@@Z"), schedule),
    NUE_CRT_AS("?_RunAndWait" TASKS("QEAA?AW4_TaskCollectionStatus@23@PEAV_UnrealizedChore@23@@Z"), run_and_wait, Done, "an exception of a chore is not kept"), E1("?_Cancel" TASKS("QEAAXXZ"), cancel),
    E1("?_ScheduleTask@_CurrentScheduler@details@Concurrency@@SAXP6AXPEAX@Z0@Z", schedule_function), E1("?_ReportUnobservedException@details@Concurrency@@YAXXZ", unobserved),
};
}  // namespace

void add_tasks() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
