// Fibers: each has its own guest stack and context, and its own host stack.
#include "kernel/api.hpp"
#include "kernel/fiber_switch.hpp"

#include <cstring>

namespace nue::legacy::xone::kernel {
namespace {

thread_local uint32_t t_exit_code = 0;
thread_local bool t_exiting = false;

void run_fiber(void* p) {
    Fiber& fiber = *static_cast<Fiber*>(p);
    uint32_t code = 0;
    try { start_guest<void>(*fiber.context, fiber.start, fiber.data); } catch (const ThreadExit& e) { code = e.code; }
    fiber.finished = true;
    leave_through_first_fiber(self(), code);                // a fiber that returns ends its thread
}

__attribute__((noinline)) void go(Thread& t, Fiber* to) {
    Fiber* from = t.fiber;
    Teb& teb = *t.teb;
    to->context->gs_base = reinterpret_cast<uint64_t>(&teb);
    t.fiber = to;
    t.running = to->context;
    teb.stack_base = to->stack.base;
    teb.stack_limit = to->stack.limit;
    teb.fiber_data = reinterpret_cast<uint64_t>(to);
    host_fiber_switch(from->host, to->host);
    // Back, possibly on another thread than the one that left.
}
__attribute__((noinline)) void throw_if_ending() { if (std::exchange(t_exiting, false)) throw ThreadExit{t_exit_code}; }

}  // namespace

uint64_t ConvertThreadToFiber(uint64_t parameter) {
    Thread& t = self();
    if (t.fiber) { set_last_error(ERROR_ALREADY_FIBER_); return 0; }
    HostFiber* host = host_fiber_from_thread();
    if (!host) { set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    auto* f = new Fiber;
    f->data = parameter;
    f->context = t.context;
    f->stack = {0, t.stack.limit, t.stack.base};
    f->host = host;
    f->converted = true;
    t.fiber = t.first_fiber = f;
    t.teb->fiber_data = reinterpret_cast<uint64_t>(f);
    return t.teb->fiber_data;
}
void DeleteThreadFiber(Thread& t) {
    Fiber* f = t.fiber;
    host_fiber_end_thread(f->host);
    t.fiber = t.first_fiber = nullptr;
    t.teb->fiber_data = 0;
    delete f;
}
int32_t ConvertFiberToThread() {
    Thread& t = self();
    if (!t.fiber) return fail(ERROR_ALREADY_THREAD_);   // ERROR_ALREADY_THREAD
    if (!t.fiber->converted) return fail(ERROR_INVALID_PARAMETER_);
    DeleteThreadFiber(t);
    return 1;
}

uint64_t CreateFiberEx(uint64_t, uint64_t reserve, uint32_t, uint64_t start, uint64_t parameter) {
    auto f = std::make_unique<Fiber>();
    const uint64_t bytes = reserve ? reserve : configuration().default_stack;
    if (!create_stack(bytes, f->stack)) { set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    f->data = parameter;
    f->start = start;
    f->context = static_cast<X64Context*>(nue_alloc(configuration().context_size, 64));
    std::memset(static_cast<void*>(f->context), 0, configuration().context_size);
    prepare_context(self(), *f->context, f->stack);
    f->host = host_fiber_create(size_t(bytes * 2 + (256 << 10)), run_fiber, f.get());
    if (!f->host) { destroy_stack(f->stack); nue_free(f->context); set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    return reinterpret_cast<uint64_t>(f.release());
}
uint64_t CreateFiber(uint64_t stack, uint64_t start, uint64_t parameter) { return CreateFiberEx(0, stack, 0, start, parameter); }

void DeleteFiber(Fiber* f) {
    if (!f) return;
    Thread& t = self();
    if (t.fiber == f) exit_thread(0);                       // as documented: the running fiber takes its thread with it
    if (f->converted) return;                               // belongs to the thread it came from
    host_fiber_destroy(f->host);
    destroy_stack(f->stack);
    nue_free(f->context);
    delete f;
}

void SwitchToFiber(Fiber* f) {
    Thread& t = self();
    if (!t.fiber) fatal("xone: SwitchToFiber on a thread that is not a fiber");
    checkpoint(t);
    if (f != t.fiber) go(t, f);
    throw_if_ending();
}

// The first fiber of a thread is the one with the stack the thread started on: only from there can the thread end.
void leave_through_first_fiber(Thread& t, uint32_t code) {
    if (!t.first_fiber) fatal("xone: a thread that is not a fiber cannot leave one");
    t_exit_code = code;
    t_exiting = true;
    go(t, t.first_fiber);
    fatal("xone: a fiber went on after its thread had ended");
}

}  // namespace nue::legacy::xone::kernel
