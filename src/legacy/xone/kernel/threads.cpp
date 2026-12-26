// Guest threads: context, stack, thread block (TEB), thread-local storage. One host thread each.
#include "kernel/api.hpp"
#include "kernel/fiber_switch.hpp"

#include "nue/power.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xone {
X64Context& current() { return *kernel::self().running; }
}  // namespace nue::legacy::xone

namespace nue::legacy::xone::kernel {
namespace {

struct TlsModule { const void* data; uint64_t bytes, zeros, alignment; };
struct Registry {
    std::mutex mutex;
    std::vector<Thread*> threads;                           // alive
    std::vector<TlsModule> modules;
    uint32_t next_id = 0x1000;
    uint64_t image = 0;
    std::atomic<ThreadNotification> notification{nullptr};
};
Registry& registry() { static auto* r = new Registry; return *r; }
constexpr uint64_t kPeb = 0x2000, kTebBytes = 0x3000;       // TEB, then the block of the process: each thread sees its own copy

void* make_block(const TlsModule& m) {
    auto* p = static_cast<uint8_t*>(nue_alloc(size_t(std::max<uint64_t>(m.bytes + m.zeros, 1)), size_t(std::max<uint64_t>(m.alignment, 16))));
    if (!p) fatal("xone: no memory for thread-local storage");
    std::memcpy(p, m.data, size_t(m.bytes));
    std::memset(p + m.bytes, 0, size_t(m.zeros));
    return p;
}

// Called with the registry locked. The guest reads the table without a lock, so it never moves: it has room for every module from the start.
constexpr size_t kMaxTlsModules = 64;
void add_blocks(Thread& t) {
    Registry& r = registry();
    if (t.tls_table.empty()) { t.tls_table.assign(kMaxTlsModules, 0); t.teb->tls_pointer = reinterpret_cast<uint64_t>(t.tls_table.data()); }
    while (t.tls_blocks.size() < r.modules.size()) {
        void* block = make_block(r.modules[t.tls_blocks.size()]);
        t.tls_table[t.tls_blocks.size()] = reinterpret_cast<uint64_t>(block);
        t.tls_blocks.push_back(block);
    }
}

void enter(Thread& t) {                                     // the thread is about to run guest code
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    add_blocks(t);
    r.threads.push_back(&t);
}

void leave(Thread& t, uint32_t code) {
    Registry& r = registry();
    {
        std::lock_guard lock(r.mutex);
        r.threads.erase(std::remove(r.threads.begin(), r.threads.end(), &t), r.threads.end());
        for (void* p : t.tls_blocks) nue_free(p);
        t.tls_blocks.clear();
    }
    t.ended_ns = nue_time_unix_ms() * 1'000'000;
    std::vector<Ref<Object>> drop;
    {
        std::lock_guard lock(dispatcher());
        t.clock.stop();
        t.exit_code = code;
        t.finished = true;
        abandon_mutexes(t, drop);
        wake(t);
    }
    destroy_stack(t.stack);
}

thread_local struct Current {
    Thread* thread = nullptr;
    ~Current() {                                            // a host thread that had attached itself ends
        if (!thread || !thread->attached) return;
        Thread* t = thread;
        leave(*t, 0);
        thread = nullptr;
        Ref<Thread>::adopt(t);                              // drops the reference the running thread had
    }
} t_current;

bool prepare(Thread& t, uint64_t stack_bytes) {
    if (!create_stack(stack_bytes, t.stack)) return false;
    t.teb_memory.assign(kTebBytes + 64, 0);
    t.teb = reinterpret_cast<Teb*>(round_up(reinterpret_cast<uint64_t>(t.teb_memory.data()), 64));
    t.context_memory.assign(configuration().context_size + 64, 0);
    t.context = t.running = reinterpret_cast<X64Context*>(round_up(reinterpret_cast<uint64_t>(t.context_memory.data()), 64));
    t.id = [] { Registry& r = registry(); std::lock_guard lock(r.mutex); return r.next_id += 4; }();
    Teb& teb = *t.teb;
    teb.self = reinterpret_cast<uint64_t>(&teb);
    teb.stack_base = t.stack.base;
    teb.stack_limit = t.stack.limit;
    teb.process_id = 0x100;
    teb.thread_id = t.id;
    teb.peb = teb.self + kPeb;
    reinterpret_cast<uint64_t*>(teb.peb)[2] = registry().image;
    prepare_context(t, *t.context, t.stack);
    t.affinity = process_affinity();
    t.created_ns = nue_time_unix_ms() * 1'000'000;
    return nue_semaphore_create(0, &t.park) == NUE_OK && nue_semaphore_create(0, &t.resume) == NUE_OK;
}

int32_t NUE_CALL thread_main(void* p) {
    Thread* t = static_cast<Thread*>(p);                    // with a reference of its own
    t_current.thread = t;
    t->clock.start();
    checkpoint(*t);
    enter(*t);
    const ThreadNotification notify = registry().notification;
    X64Context& c = *t->context;
    uint32_t code = 0;
    try {
        if (notify) notify(c, true);
        code = start_guest<uint32_t>(c, t->start, t->parameter);
    } catch (const ThreadExit& e) { code = e.code; }
    if (t->fiber) { DeleteThreadFiber(*t); c.r[RSP] = t->stack.base - 0x100; }
    if (notify) try { notify(c, false); } catch (const ThreadExit&) {}
    leave(*t, code);
    t_current.thread = nullptr;
    Ref<Thread>::adopt(t);
    return int32_t(code);
}

nue_thread_priority host_priority(int32_t p) {              // never above HIGH: a guest thread must not starve the engine's audio thread
    if (p <= -2) return NUE_THREAD_PRIORITY_LOW;
    if (p <= 0) return NUE_THREAD_PRIORITY_NORMAL;
    return p == 1 ? NUE_THREAD_PRIORITY_ABOVE_NORMAL : NUE_THREAD_PRIORITY_HIGH;
}

Ref<Thread> thread_of(Handle handle) {
    if (handle == kCurrentThread) return Ref<Thread>(&self());
    return find<Thread>(handle, Kind::Thread);
}

}  // namespace

bool create_stack(uint64_t bytes, GuestStack& out) {
    nue_vm_info info{};
    info.struct_size = sizeof info;
    nue_vm_get_info(&info);
    const uint64_t page = info.page_size;
    bytes = round_up(std::max<uint64_t>(bytes, 64 << 10), page) + page;
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = bytes;
    void* base = nullptr;
    if (nue_vm_reserve(&desc, &out.region, &base) != NUE_OK) return false;
    if (nue_vm_commit(out.region, page, bytes - page, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) { nue_vm_release(out.region); out = {}; return false; }
    out.limit = reinterpret_cast<uint64_t>(base) + page;    // the page below stays without memory: an overflow stops there
    out.base = reinterpret_cast<uint64_t>(base) + bytes;
    taken_again(base, bytes);
    return true;
}
void destroy_stack(GuestStack& stack) { if (stack.region) nue_vm_release(stack.region); stack = {}; }

void prepare_context(const Thread& thread, X64Context& c, const GuestStack& stack) {
    c.gs_base = reinterpret_cast<uint64_t>(thread.teb);
    c.r[RSP] = stack.base - 0x100;
    c.mxcsr = 0x1F80;
}

Thread::Thread() : Waitable(Kind::Thread) {}
Thread::~Thread() {
    if (host) nue_thread_detach(host);
    if (park) nue_semaphore_destroy(park);
    if (resume) nue_semaphore_destroy(resume);
    destroy_stack(stack);
}

Thread* self_or_null() { return t_current.thread; }
Thread& attach_thread(uint64_t stack_bytes) {
    if (t_current.thread) return *t_current.thread;
    auto* t = new Thread;
    t->attached = true;
    if (!prepare(*t, stack_bytes)) fatal("xone: no memory for the guest stack of a host thread");
    t_current.thread = t;
    t->clock.start();
    enter(*t);
    return *t;
}
#if defined(_MSC_VER) || defined(__clang__) || defined(__GNUC__)
__attribute__((noinline))                                   // a fiber may go on in another host thread: the address of a thread_local must not be remembered
#endif
Thread& self() { Thread* t = t_current.thread; return t ? *t : attach_thread(1 << 20); }

void set_last_error(uint32_t error) { self().teb->last_error = error; }
uint32_t last_error() { return self().teb->last_error; }

void checkpoint_slow(Thread& t) { while (t.suspended.load() > 0) nue_semaphore_wait(t.resume, -1); }

uint32_t add_tls_module(const void* data, uint64_t bytes, uint64_t zeros, uint64_t alignment) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.modules.size() == kMaxTlsModules) fatal("xone: too many modules with thread-local storage");
    r.modules.push_back({data, bytes, zeros, alignment});
    for (Thread* t : r.threads) add_blocks(*t);
    return uint32_t(r.modules.size() - 1);
}
void set_thread_notification(ThreadNotification n) { registry().notification = n; }
void set_process_image(uint64_t base) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    r.image = base;
    for (Thread* t : r.threads) reinterpret_cast<uint64_t*>(t->teb->peb)[2] = base;
}

uint64_t process_affinity() { return configuration().processors >= 64 ? ~0ull : (1ull << configuration().processors) - 1; }

void exit_thread(uint32_t code) {
    Thread& t = self();
    if (t.fiber && !t.fiber->converted) leave_through_first_fiber(t, code);       // the exception cannot cross to the thread's own stack: go there first
    throw ThreadExit{code};
}

// ---------------------------------------------------------------------------------------------------- imports
Handle CreateThread(void*, uint64_t stack, uint64_t start, uint64_t parameter, uint32_t flags, uint32_t* id) {
    constexpr uint32_t kSuspended = 4;
    const uint64_t bytes = std::max(stack, configuration().default_stack);
    Ref<Thread> t = Ref<Thread>::adopt(new Thread);
    if (!prepare(*t, bytes)) { set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    t->start = start;
    t->parameter = parameter;
    t->suspended = flags & kSuspended ? 1 : 0;
    const Handle handle = open_handle(t);
    if (!handle) { set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    if (id) *id = t->id;
    nue_thread_desc desc{};
    desc.struct_size = sizeof desc;
    desc.name = "guest";
    // Recompiled functions also use the host's stack: their C++ frames, and those of the layer's functions on top.
    desc.stack_size = uint32_t(std::min<uint64_t>(bytes * 2 + (1 << 20), 256 << 20));
    desc.priority = NUE_THREAD_PRIORITY_NORMAL;
    t->references.fetch_add(1);                             // the running thread's
    nue_thread host_thread = 0;
    if (nue_thread_create(&desc, thread_main, t.get(), &host_thread) != NUE_OK) {
        t->references.fetch_sub(1);
        close_handle(handle);
        set_last_error(ERROR_NOT_ENOUGH_MEMORY_);
        return 0;
    }
    std::lock_guard lock(dispatcher());
    t->host = host_thread;
    if (t->priority) nue_thread_set_priority(host_thread, host_priority(t->priority));
    return handle;
}
void ExitThread(uint32_t code) { exit_thread(code); }
Handle OpenThread(uint32_t, int32_t, uint32_t id) {
    Ref<Thread> found;
    {
        Registry& r = registry();
        std::lock_guard lock(r.mutex);
        for (Thread* t : r.threads) if (t->id == id) found = Ref<Thread>(t);
    }
    if (!found) { set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
    return open_handle(found);
}
uint32_t GetCurrentThreadId() { return self().id; }
Handle GetCurrentThread() { return kCurrentThread; }
Handle GetCurrentProcess() { return kInvalidHandle; }
uint32_t GetCurrentProcessId() { return 0x100; }
uint32_t GetThreadId(Handle handle) { const auto t = thread_of(handle); return t ? t->id : 0; }

int32_t GetExitCodeThread(Handle handle, uint32_t* code) {
    const auto t = thread_of(handle);
    if (!t) return 0;
    *code = t->exit_code;
    return 1;
}
uint32_t ResumeThread(Handle handle) {
    const auto t = thread_of(handle);
    if (!t) return ~0u;
    int32_t n = t->suspended.load();
    while (n > 0 && !t->suspended.compare_exchange_weak(n, n - 1)) {}
    if (n == 1) nue_semaphore_post(t->resume);
    return uint32_t(n);
}
uint32_t SuspendThread(Handle handle) {
    const auto t = thread_of(handle);
    if (!t) return ~0u;
    if (t->finished) { set_last_error(ERROR_ACCESS_DENIED_); return ~0u; }
    int32_t n = t->suspended.load();
    do if (n == 127) { set_last_error(156 /* ERROR_SIGNAL_REFUSED */); return ~0u; } while (!t->suspended.compare_exchange_weak(n, n + 1));
    if (t.get() == self_or_null()) checkpoint(*t);
    return uint32_t(n);
}
int32_t SetThreadPriority(Handle handle, int32_t priority) {
    const auto t = thread_of(handle);
    if (!t) return 0;
    if (!((priority >= -2 && priority <= 2) || priority == 15 || priority == -15)) return fail(ERROR_INVALID_PARAMETER_);
    std::lock_guard lock(dispatcher());
    t->priority = priority;
    if (t->host && !t->finished) nue_thread_set_priority(t->host, host_priority(priority));
    return 1;
}
int32_t GetThreadPriority(Handle handle) { const auto t = thread_of(handle); return t ? t->priority : 0x7FFFFFFF; }

uint64_t SetThreadAffinityMask(Handle handle, uint64_t mask) {
    const auto t = thread_of(handle);
    if (!t) return 0;
    if (!mask || mask & ~process_affinity()) { set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
    std::lock_guard lock(dispatcher());
    if (configuration().forward_affinity && t->host && !t->finished) nue_thread_set_affinity(t->host, mask);
    return std::exchange(t->affinity, mask);
}
struct ProcessorNumber { uint16_t group; uint8_t number, reserved; };
int32_t SetThreadIdealProcessorEx(Handle handle, const void* ideal, void* previous) {          // a hint: kept nowhere
    const auto t = thread_of(handle);
    if (!t) return 0;
    const auto& n = *static_cast<const ProcessorNumber*>(ideal);
    if (n.group || n.number >= configuration().processors) return fail(ERROR_INVALID_PARAMETER_);
    if (previous) *static_cast<ProcessorNumber*>(previous) = n;
    return 1;
}
int32_t GetProcessAffinityMask(Handle, uint64_t* process, uint64_t* system) { *process = *system = process_affinity(); return 1; }
int32_t SetProcessAffinityMask(Handle, uint64_t mask) { return mask && !(mask & ~process_affinity()) ? 1 : fail(ERROR_INVALID_PARAMETER_); }

int32_t GetThreadTimes(Handle handle, uint64_t* created, uint64_t* ended, uint64_t* kernel, uint64_t* user) {
    const auto t = thread_of(handle);
    if (!t) return 0;
    constexpr uint64_t kEpoch = 116444736000000000ull;      // 1601 to 1970, in 100 ns
    std::lock_guard lock(dispatcher());                     // the clock ends with the thread
    *created = kEpoch + uint64_t(t->created_ns / 100);
    *ended = t->finished ? kEpoch + uint64_t(t->ended_ns / 100) : 0;
    *kernel = 0;                                            // all of it is reported as user time
    *user = uint64_t(t->clock.ns() / 100);
    return 1;
}

// Titles wait by yielding in a loop: the console gave them whole cores, here it keeps one busy and warm for nothing. A thread that yields again and again with
// nothing done in between spins a little, and then naps between one look and the next.
static void give_way(Thread& t) {
    constexpr int64_t kWork = 100'000, kSpin = 200'000, kNap = 200'000;    // ns: more than kWork between two yields is work; Windows rounds the nap to 0.5 ms
    const int64_t now = nue_time_ns();
    if (now - t.yielded_ns > kWork) t.yields_since_ns = now;
    if (now - t.yields_since_ns > kSpin) nue_sleep_ns(kNap, NUE_SLEEP_COARSE);
    else nue_thread_yield();
    t.yielded_ns = nue_time_ns();                                          // after the nap: it is no work
}
int32_t SwitchToThread() { Thread& t = self(); checkpoint(t); give_way(t); checkpoint(t); return 1; }
uint32_t SleepEx(uint32_t milliseconds, int32_t) {
    Thread& t = self();
    checkpoint(t);
    if (milliseconds == 0) give_way(t);
    else if (milliseconds == kInfinite) for (;;) { nue_sleep_ns(100'000'000, NUE_SLEEP_COARSE); checkpoint(t); }
    else nue_sleep_ns(int64_t(milliseconds) * 1'000'000, NUE_SLEEP_COARSE);
    checkpoint(t);
    return 0;
}
void Sleep(uint32_t milliseconds) { SleepEx(milliseconds, 0); }

// ---- Thread local storage by index
namespace { std::mutex g_tls_mutex; bool g_tls_used[kTlsSlots]; }
uint32_t TlsAlloc() {
    std::lock_guard lock(g_tls_mutex);
    for (uint32_t i = 0; i < kTlsSlots; ++i) if (!g_tls_used[i]) { g_tls_used[i] = true; return i; }
    set_last_error(259 /* ERROR_NO_MORE_ITEMS */);
    return ~0u;
}
static uint64_t* tls_slot(Thread& t, uint32_t index, bool create) {
    if (index < 64) return &t.teb->tls_slots[index];
    if (index >= kTlsSlots) return nullptr;
    if (!t.tls_expansion) {
        if (!create) return nullptr;
        t.tls_expansion = std::make_unique<uint64_t[]>(1024);
        t.teb->tls_expansion = reinterpret_cast<uint64_t>(t.tls_expansion.get());
    }
    return &t.tls_expansion[index - 64];
}
int32_t TlsFree(uint32_t index) {
    {
        std::lock_guard lock(g_tls_mutex);
        if (index >= kTlsSlots || !g_tls_used[index]) return fail(ERROR_INVALID_PARAMETER_);
        g_tls_used[index] = false;
    }
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    for (Thread* t : r.threads) if (uint64_t* p = tls_slot(*t, index, false)) *p = 0;
    return 1;
}
uint64_t TlsGetValue(uint32_t index) {
    Thread& t = self();
    if (index >= kTlsSlots) { set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
    set_last_error(0);
    const uint64_t* p = tls_slot(t, index, false);
    return p ? *p : 0;
}
int32_t TlsSetValue(uint32_t index, uint64_t value) {
    if (index >= kTlsSlots) return fail(ERROR_INVALID_PARAMETER_);
    *tls_slot(self(), index, true) = value;
    return 1;
}

}  // namespace nue::legacy::xone::kernel
