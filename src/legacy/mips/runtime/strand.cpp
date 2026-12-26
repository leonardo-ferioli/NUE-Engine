// The switch itself is the one of src/legacy/xone/kernel/fiber_switch.cpp, NUE's own: Windows fibers, and on the other systems the registers that a call must preserve kept on the
// stack that stops. Here it carries strands, which know who runs and free the ones that ended.
#include "nue_legacy/mips/strand.hpp"

#include <cstdint>
#include <cstdlib>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace nue::legacy::mips {

struct Strand::Impl {
    struct First { Entry entry = nullptr; void* argument = nullptr; };
    Strand strand;
    First first;
    bool adopted = false;
#if defined(_WIN32)
    void* fiber = nullptr;
    bool was_fiber = false;
#else
    void* top = nullptr;
    void* memory = nullptr;
    size_t bytes = 0;
#endif
    Impl() { strand.impl_ = this; }
    static Impl* of(Strand* s) { return s->impl_; }
};

namespace {
// All strands of a machine share one host thread, so an address of these that the compiler computed before a switch is still right after it.
thread_local Strand* t_current = nullptr;
thread_local Strand* t_ended = nullptr;
}  // namespace

Strand* Strand::current() { return t_current; }

static void bury() {                                               // frees the strand that handed over with leave()
    Strand* ended = t_ended;
    t_ended = nullptr;
    if (ended) Strand::destroy(ended);
}

#if defined(_WIN32)

static void WINAPI start(void* parameter) {
    struct First { void (*entry)(void*); void* argument; };        // Strand::Impl::First, which lives as long as the fiber
    bury();
    const First first = *static_cast<const First*>(parameter);
    first.entry(first.argument);
    std::abort();                                                  // entry returned
}

Strand* Strand::adopt() {
    if (t_current) return nullptr;
    auto* s = new Impl;
    s->adopted = true;
    s->was_fiber = IsThreadAFiber() != FALSE;
    s->fiber = s->was_fiber ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    if (!s->fiber) { delete s; return nullptr; }
    t_current = &s->strand;
    return t_current;
}

Strand* Strand::create(Entry entry, void* argument, size_t stack_bytes) {
    auto* s = new Impl;
    s->first = {entry, argument};
    s->fiber = CreateFiberEx(0, stack_bytes, FIBER_FLAG_FLOAT_SWITCH, start, &s->first);
    if (!s->fiber) { delete s; return nullptr; }
    return &s->strand;
}

void Strand::switch_to(Strand* next) {
    if (next == t_current) return;
    t_current = next;
    SwitchToFiber(Impl::of(next)->fiber);
    bury();
}

void Strand::destroy(Strand* strand) {
    if (!strand) return;
    Impl* s = Impl::of(strand);
    if (s->adopted) {
        if (!s->was_fiber) ConvertFiberToThread();
        t_current = nullptr;
    } else {
        DeleteFiber(s->fiber);
    }
    delete s;
}

#else

#if defined(__APPLE__)
#define NUE_MIPS_SYMBOL "_nue_mips_switch_stack"
#else
#define NUE_MIPS_SYMBOL "nue_mips_switch_stack"
#endif

// void nue_mips_switch_stack(void** save, void* load): keeps the registers a call must preserve on the present stack, saves its top and takes the other one.
#if defined(__x86_64__)
__asm__(".text\n.globl " NUE_MIPS_SYMBOL "\n" NUE_MIPS_SYMBOL ":\n"
        "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n  subq $8, %rsp\n  stmxcsr (%rsp)\n  fnstcw 4(%rsp)\n"
        "  movq %rsp, (%rdi)\n  movq %rsi, %rsp\n"
        "  ldmxcsr (%rsp)\n  fldcw 4(%rsp)\n  addq $8, %rsp\n  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n  ret\n");
#elif defined(__aarch64__)
__asm__(".text\n.globl " NUE_MIPS_SYMBOL "\n.p2align 2\n" NUE_MIPS_SYMBOL ":\n"
        "  sub sp, sp, #176\n"
        "  stp x19, x20, [sp, #0]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
        "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n  mrs x9, fpcr\n  str x9, [sp, #160]\n"
        "  mov x9, sp\n  str x9, [x0]\n  mov sp, x1\n"
        "  ldr x9, [sp, #160]\n  msr fpcr, x9\n"
        "  ldp x19, x20, [sp, #0]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
        "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n  add sp, sp, #176\n  ret\n");
#else
#error "legacy_mips: no strand switch for this processor"
#endif
extern "C" void nue_mips_switch_stack(void** save, void* load);

static thread_local void (*t_entry)(void*) = nullptr;
static thread_local void* t_argument = nullptr;
[[noreturn]] static void start() noexcept {
    void (*entry)(void*) = t_entry;
    void* argument = t_argument;
    bury();
    entry(argument);
    std::abort();                                                  // entry returned
}

Strand* Strand::adopt() {
    if (t_current) return nullptr;
    auto* s = new Impl;
    s->adopted = true;
    t_current = &s->strand;
    return t_current;
}

Strand* Strand::create(Entry entry, void* argument, size_t stack_bytes) {
    const size_t page = size_t(sysconf(_SC_PAGESIZE)), bytes = ((stack_bytes + page - 1) & ~(page - 1)) + page;
    void* memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) return nullptr;
    mprotect(memory, page, PROT_NONE);                             // a guest that recurses without end stops here
    auto* s = new Impl;
    s->first = {entry, argument};
    s->memory = memory;
    s->bytes = bytes;
    auto* top = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(memory) + bytes);
#if defined(__x86_64__)
    top -= 2;
    top[0] = reinterpret_cast<uint64_t>(&start);                   // `ret` leaves the stack as after a call
    top[1] = 0;
    top -= 7;
    for (int i = 0; i < 7; ++i) top[i] = 0;
    uint32_t mxcsr;
    uint16_t control;
    __asm__("stmxcsr %0\n fnstcw %1" : "=m"(mxcsr), "=m"(control));
    top[0] = uint64_t(control) << 32 | mxcsr;
#else
    top -= 22;
    for (int i = 0; i < 22; ++i) top[i] = 0;
    top[11] = reinterpret_cast<uint64_t>(&start);                  // x30
    __asm__("mrs %0, fpcr" : "=r"(top[20]));
#endif
    s->top = top;
    return &s->strand;
}

void Strand::switch_to(Strand* next) {
    if (next == t_current) return;
    Impl* from = Impl::of(t_current);
    Impl* to = Impl::of(next);
    t_current = next;
    t_entry = to->first.entry;
    t_argument = to->first.argument;
    nue_mips_switch_stack(&from->top, to->top);
    bury();
}

void Strand::destroy(Strand* strand) {
    if (!strand) return;
    Impl* s = Impl::of(strand);
    if (s->adopted) t_current = nullptr;
    else munmap(s->memory, s->bytes);
    delete s;
}

#endif

void Strand::leave(Strand* next) {
    t_ended = t_current;
    switch_to(next);
    std::abort();                                                  // somebody switched to a strand that had ended
}

}  // namespace nue::legacy::mips
