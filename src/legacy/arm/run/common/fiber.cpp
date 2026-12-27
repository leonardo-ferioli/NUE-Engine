// Fibers: the ones of Windows there, and elsewhere a switch of a few instructions, without a system call: ucontext saves the signal mask with one each time. It began as
// src/legacy/xone/kernel/fiber_switch.cpp, which is private to its layer; new here are what C++ keeps for a thread about exceptions, and what the sanitizers have to be told.
#include "nue_legacy/arm/fiber.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <cstdint>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace nue::legacy::arm {
struct Fiber {
    void* fiber = nullptr;
    void (*entry)(void*) = nullptr;
    void* argument = nullptr;
    uint64_t control = 0;
    bool was_fiber = false;
};
#if defined(__x86_64__)
static uint64_t control() { return _mm_getcsr(); }
static void set_control(uint64_t v) { _mm_setcsr(uint32_t(v)); }
#else
static uint64_t control() { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
static void set_control(uint64_t v) { __asm__ volatile("msr fpcr, %0" : : "r"(v)); }
#endif
static void WINAPI start(void* p) noexcept {
    auto* const f = static_cast<Fiber*>(p);
    set_control(f->control);                                                    // Windows begins with its own
    f->entry(f->argument);
    stop("arm: the function of a fiber returned");
}
Fiber* fiber_from_thread() {
    auto* const f = new Fiber;
    f->was_fiber = IsThreadAFiber();
    f->fiber = f->was_fiber ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    if (!f->fiber) { delete f; return nullptr; }
    return f;
}
void fiber_end_thread(Fiber* f) { if (!f->was_fiber) ConvertFiberToThread(); delete f; }
Fiber* fiber_create(size_t stack_bytes, void (*entry)(void*), void* argument) {
    auto* const f = new Fiber;
    f->entry = entry;
    f->argument = argument;
    f->control = control();
    f->fiber = CreateFiberEx(0, stack_bytes, FIBER_FLAG_FLOAT_SWITCH, start, f);      // reserved; it grows by a guard page of its own
    if (!f->fiber) { delete f; return nullptr; }
    return f;
}
void fiber_destroy(Fiber* f) { DeleteFiber(f->fiber); delete f; }
void fiber_switch(Fiber* from, Fiber* to) { if (from != to) SwitchToFiber(to->fiber); }
}  // namespace nue::legacy::arm

#else
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NUE_ARM_ASAN 1
#include <sanitizer/asan_interface.h>
#include <sanitizer/common_interface_defs.h>
#endif
#if __has_feature(thread_sanitizer)
#define NUE_ARM_TSAN 1
#include <sanitizer/tsan_interface.h>
#endif
#endif

#if defined(__APPLE__)
#define NUE_ARM_SWITCH "_nue_arm_switch_stack"
#define NUE_ARM_BEGIN "_nue_arm_begin_stack"
#else
#define NUE_ARM_SWITCH "nue_arm_switch_stack"
#define NUE_ARM_BEGIN "nue_arm_begin_stack"
#endif

// void nue_arm_switch_stack(void** save, void* load): keeps the registers a call must preserve on the present stack, saves its top and takes the other one. The rounding and
// flush modes are among them; writing them is slow on some processors, so arm64 writes them when they differ.
// nue_arm_begin_stack: where the first switch to a stack returns to. Calls the function in the second kept register with the first as its argument.
#if defined(__x86_64__)
__asm__(".text\n.globl " NUE_ARM_SWITCH "\n" NUE_ARM_SWITCH ":\n"
        "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n  subq $8, %rsp\n  stmxcsr (%rsp)\n  fnstcw 4(%rsp)\n"
        "  movq %rsp, (%rdi)\n  movq %rsi, %rsp\n"
        "  ldmxcsr (%rsp)\n  fldcw 4(%rsp)\n  addq $8, %rsp\n  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n  ret\n"
        ".globl " NUE_ARM_BEGIN "\n" NUE_ARM_BEGIN ":\n"
        "  movq %r12, %rdi\n  jmpq *%r13\n");
#elif defined(__aarch64__)
__asm__(".text\n.globl " NUE_ARM_SWITCH "\n.p2align 2\n" NUE_ARM_SWITCH ":\n"
        "  sub sp, sp, #176\n"
        "  stp x19, x20, [sp, #0]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
        "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n  mrs x10, fpcr\n  str x10, [sp, #160]\n"
        "  mov x9, sp\n  str x9, [x0]\n  mov sp, x1\n"
        "  ldr x9, [sp, #160]\n  cmp x9, x10\n  b.eq 1f\n  msr fpcr, x9\n1:\n"
        "  ldp x19, x20, [sp, #0]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
        "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n  add sp, sp, #176\n  ret\n"
        ".globl " NUE_ARM_BEGIN "\n.p2align 2\n" NUE_ARM_BEGIN ":\n"
        "  mov x0, x19\n  mov x16, x20\n  mov x30, xzr\n  br x16\n");
#else
#error "legacy_arm: no fiber switch for this processor"
#endif
extern "C" void nue_arm_switch_stack(void** save, void* load);
extern "C" void nue_arm_begin_stack();

// The C++ runtime's record of a thread: the exceptions that are being handled, and how many are on their way (Itanium C++ ABI, 2.2.2). Two fibers that are both inside a
// `catch` would take each other's.
extern "C" void* __cxa_get_globals() noexcept;

namespace nue::legacy::arm {
struct Exceptions { void* handled = nullptr; unsigned int on_their_way = 0; };

struct Fiber {
    void* top = nullptr;                                                        // its stack pointer while it does not run
    void* memory = nullptr;                                                     // null: the stack of a thread
    size_t bytes = 0;                                                           // of `memory`, the guard page at its low end included
    void (*entry)(void*) = nullptr;
    void* argument = nullptr;
    Exceptions exceptions;
    Fiber* before = nullptr;                                                    // who switched here last
    const void* low = nullptr;                                                  // the stack, for the address sanitizer. A thread's own is told at its first switch
    size_t size = 0;
    void* fake_stack = nullptr;
    void* thread = nullptr;                                                     // what the thread sanitizer takes it for
};

static void leaves([[maybe_unused]] Fiber* from, [[maybe_unused]] Fiber* to) {
#if defined(NUE_ARM_ASAN)
    __sanitizer_start_switch_fiber(&from->fake_stack, to->low, to->size);
#endif
#if defined(NUE_ARM_TSAN)
    __tsan_switch_to_fiber(to->thread, 0);
#endif
}
static void arrives([[maybe_unused]] Fiber* here) {
#if defined(NUE_ARM_ASAN)
    __sanitizer_finish_switch_fiber(here->fake_stack, &here->before->low, &here->before->size);
#endif
}
[[noreturn]] static void start(Fiber* f) noexcept {
    arrives(f);
    f->entry(f->argument);
    stop("arm: the function of a fiber returned");
}

Fiber* fiber_from_thread() {
    auto* const f = new Fiber;
#if defined(NUE_ARM_TSAN)
    f->thread = __tsan_get_current_fiber();
#endif
    return f;
}
void fiber_end_thread(Fiber* f) { delete f; }

Fiber* fiber_create(size_t stack_bytes, void (*entry)(void*), void* argument) {
    const size_t page = size_t(sysconf(_SC_PAGESIZE)), bytes = ((stack_bytes + page - 1) & ~(page - 1)) + page;
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#if defined(MAP_NORESERVE)
    flags |= MAP_NORESERVE;                                                     // most of it is never touched
#endif
#if defined(MAP_STACK)
    flags |= MAP_STACK;
#endif
    void* const memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, flags, -1, 0);
    if (memory == MAP_FAILED) return nullptr;
    if (mprotect(memory, page, PROT_NONE) != 0) { munmap(memory, bytes); return nullptr; }
    auto* const f = new Fiber;
    f->memory = memory;
    f->bytes = bytes;
    f->low = static_cast<uint8_t*>(memory) + page;
    f->size = bytes - page;
    f->entry = entry;
    f->argument = argument;
#if defined(NUE_ARM_TSAN)
    f->thread = __tsan_create_fiber(0);
#endif
    // The stack as nue_arm_switch_stack would have left it: the floating-point mode of whoever creates it, zeros, and the two registers of nue_arm_begin_stack.
    auto* top = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(memory) + bytes);
    void (*const first)(Fiber*) = &start;
#if defined(__x86_64__)
    top -= 9;                                                                   // mode, r15 r14 r13 r12 rbx rbp, return address; and one of 0 where backtraces end
    std::memset(top, 0, 9 * sizeof *top);
    uint32_t mxcsr;
    uint16_t x87;
    __asm__ volatile("stmxcsr %0\n fnstcw %1" : "=m"(mxcsr), "=m"(x87));
    top[0] = uint64_t(x87) << 32 | mxcsr;
    top[3] = reinterpret_cast<uint64_t>(first);
    top[4] = reinterpret_cast<uint64_t>(f);
    top[7] = reinterpret_cast<uint64_t>(&nue_arm_begin_stack);
#else
    top -= 22;                                                                  // x19 to x30, d8 to d15, mode
    std::memset(top, 0, 22 * sizeof *top);
    top[0] = reinterpret_cast<uint64_t>(f);
    top[1] = reinterpret_cast<uint64_t>(first);
    top[11] = reinterpret_cast<uint64_t>(&nue_arm_begin_stack);
    __asm__ volatile("mrs %0, fpcr" : "=r"(top[20]));
#endif
    f->top = top;
    return f;
}
void fiber_destroy(Fiber* f) {
#if defined(NUE_ARM_ASAN)
    __asan_unpoison_memory_region(f->low, f->size);                             // frames that were never left
#endif
#if defined(NUE_ARM_TSAN)
    __tsan_destroy_fiber(f->thread);
#endif
    munmap(f->memory, f->bytes);
    delete f;
}
void fiber_switch(Fiber* from, Fiber* to) {
    if (from == to) return;
    void* const record = __cxa_get_globals();
    std::memcpy(&from->exceptions, record, sizeof from->exceptions);
    std::memcpy(record, &to->exceptions, sizeof to->exceptions);
    to->before = from;
    leaves(from, to);
    nue_arm_switch_stack(&from->top, to->top);
    arrives(from);
}
}  // namespace nue::legacy::arm
#endif
