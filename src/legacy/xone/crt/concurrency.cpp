// The Concurrency Runtime's own locks and waits. Its tasks: tasks.cpp, task_pool.cpp, cancellation.cpp.
#include "crt/crt.hpp"
#include "crt/task_pool.hpp"
#include "kernel/address_wait.hpp"
#include "kernel/api.hpp"

#include <iterator>

namespace nue::legacy::xone::crt {
namespace {

// The state lives in the first word of the object, which is larger than that (the public concrt.h): 0 free, 1 taken, 2 taken and somebody waits.
struct Lock { std::atomic<int32_t> state; };
Lock* lock_new(Lock* l) { l->state = 0; return l; }
void lock_destroy(Lock*) {}
void lock_take(Lock* l) {
    int32_t seen = 0;
    if (l->state.compare_exchange_strong(seen, 1, std::memory_order_acq_rel)) return;
    const pool::Waiting waiting;
    while (l->state.exchange(2, std::memory_order_acq_rel) != 0) kernel::wait_address(l->state, 2);
}
void lock_release(Lock* l) { if (l->state.exchange(0, std::memory_order_acq_rel) == 2) kernel::wake_one(l->state); }
struct Scoped { Lock* lock; };
Scoped* scoped_new(Scoped* s, Lock* l) { s->lock = l; lock_take(l); return s; }
void scoped_destroy(Scoped* s) { lock_release(s->lock); }

// Manual reset, as Concurrency::event is.
Lock* event_new(Lock* e) { e->state = 0; return e; }
void event_set(Lock* e) { e->state.store(1, std::memory_order_release); kernel::wake_all(e->state); }
void event_reset(Lock* e) { e->state.store(0, std::memory_order_release); }
uint64_t event_wait(Lock* e, uint32_t milliseconds) {
    if (e->state.load(std::memory_order_acquire)) return 0;
    if (!milliseconds) return ~0ull;                                             // COOPERATIVE_WAIT_TIMEOUT
    const pool::Waiting waiting;
    const uint64_t start = kernel::GetTickCount64();
    while (!e->state.load(std::memory_order_acquire)) {
        int64_t left = -1;
        if (milliseconds != kernel::kInfinite) {
            const uint64_t gone = kernel::GetTickCount64() - start;
            if (gone >= milliseconds) return ~0ull;
            left = int64_t(milliseconds - gone) * 1000000;
        }
        kernel::wait_address(e->state, 0, left);
    }
    return 0;
}

struct Spin { std::atomic<int32_t>* flag; };
Spin* spin_new(Spin* s, std::atomic<int32_t>* flag) {
    s->flag = flag;
    for (int i = 0; flag->exchange(1, std::memory_order_acq_rel); ++i) if (i > 100) kernel::Sleep(i > 1000 ? 1 : 0);
    return s;
}
void spin_destroy(Spin* s) { s->flag->store(0, std::memory_order_release); }

uint64_t* inline_depth() { thread_local uint64_t depth = 0; return &depth; }
void wait(uint32_t milliseconds) { const pool::Waiting waiting; kernel::Sleep(milliseconds); }

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
const Export kExports[] = {
    E1("??0critical_section@Concurrency@@QEAA@XZ", lock_new), E1("??1critical_section@Concurrency@@QEAA@XZ", lock_destroy), E1("?lock@critical_section@Concurrency@@QEAAXXZ", lock_take),
    E1("?unlock@critical_section@Concurrency@@QEAAXXZ", lock_release), E1("??0scoped_lock@critical_section@Concurrency@@QEAA@AEAV12@@Z", scoped_new), E1("??1scoped_lock@critical_section@Concurrency@@QEAA@XZ", scoped_destroy),
    E1("??0event@Concurrency@@QEAA@XZ", event_new), E1("??1event@Concurrency@@QEAA@XZ", lock_destroy), E1("?set@event@Concurrency@@QEAAXXZ", event_set), E1("?reset@event@Concurrency@@QEAAXXZ", event_reset),
    E1("?wait@event@Concurrency@@QEAA_KI@Z", event_wait), E1("??0_SpinLock@details@Concurrency@@QEAA@AECJ@Z", spin_new), E1("??1_SpinLock@details@Concurrency@@QEAA@XZ", spin_destroy),
    E1("?_GetCurrentInlineDepth@_StackGuard@details@Concurrency@@CAAEA_KXZ", inline_depth), NUE_CRT_AS("?_Oversubscribe@_Context@details@Concurrency@@SAX_N@Z", pool::oversubscribe, Done, ""),
    E1("?wait@Concurrency@@YAXI@Z", wait),
};
}  // namespace
void add_concurrency() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
