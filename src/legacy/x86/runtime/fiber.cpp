// Written after src/legacy/xone/kernel/fiber_switch.cpp, under names of this module: that file is private to its layer.
#include "nue_legacy/x86/fiber.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace nue::legacy::x86 {
struct HostFiber { void* fiber = nullptr; void (*entry)(void*) = nullptr; void* argument = nullptr; bool was_fiber = false; };
static void WINAPI start(void* p) { auto* f = static_cast<HostFiber*>(p); f->entry(f->argument); }
HostFiber* fiber_from_thread() {
    auto* f = new HostFiber;
    f->was_fiber = IsThreadAFiber();
    f->fiber = f->was_fiber ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH);
    if (!f->fiber) { delete f; return nullptr; }
    return f;
}
void fiber_end_thread(HostFiber* f) { if (!f->was_fiber) ConvertFiberToThread(); delete f; }
HostFiber* fiber_create(size_t stack_bytes, void (*entry)(void*), void* argument) {
    auto* f = new HostFiber;
    f->entry = entry;
    f->argument = argument;
    f->fiber = CreateFiberEx(0, stack_bytes, FIBER_FLAG_FLOAT_SWITCH, start, f);
    if (!f->fiber) { delete f; return nullptr; }
    return f;
}
void fiber_destroy(HostFiber* f) { DeleteFiber(f->fiber); delete f; }
void fiber_switch(HostFiber*, HostFiber* to) { SwitchToFiber(to->fiber); }
}  // namespace nue::legacy::x86

#else
#include <cstdint>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__APPLE__)
#define NUE_X86_SWITCH "_nue_x86_switch_stack"
#else
#define NUE_X86_SWITCH "nue_x86_switch_stack"
#endif

// void nue_x86_switch_stack(void** save, void* load): keeps the registers a call must preserve on the present stack, saves its top and takes the other one.
#if defined(__x86_64__)
__asm__(".text\n.globl " NUE_X86_SWITCH "\n" NUE_X86_SWITCH ":\n"
        "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n  subq $8, %rsp\n  stmxcsr (%rsp)\n  fnstcw 4(%rsp)\n"
        "  movq %rsp, (%rdi)\n  movq %rsi, %rsp\n"
        "  ldmxcsr (%rsp)\n  fldcw 4(%rsp)\n  addq $8, %rsp\n  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n  ret\n");
#elif defined(__aarch64__)
__asm__(".text\n.globl " NUE_X86_SWITCH "\n.p2align 2\n" NUE_X86_SWITCH ":\n"
        "  sub sp, sp, #176\n"
        "  stp x19, x20, [sp, #0]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
        "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n  mrs x9, fpcr\n  str x9, [sp, #160]\n"
        "  mov x9, sp\n  str x9, [x0]\n  mov sp, x1\n"
        "  ldr x9, [sp, #160]\n  msr fpcr, x9\n"
        "  ldp x19, x20, [sp, #0]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
        "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n  add sp, sp, #176\n  ret\n");
#else
#error "legacy_x86: no fiber switch for this processor"
#endif
extern "C" void nue_x86_switch_stack(void** save, void* load);

// The exceptions a thread is handling (a pointer and a count) belong to the fiber that handles them.
namespace __cxxabiv1 { struct __cxa_eh_globals; extern "C" __cxa_eh_globals* __cxa_get_globals() noexcept; }

namespace nue::legacy::x86 {
struct HostFiber { void* top = nullptr; void* memory = nullptr; size_t bytes = 0; void (*entry)(void*) = nullptr; void* argument = nullptr; void* exceptions[2] = {}; };
static thread_local HostFiber* t_starting = nullptr;
[[noreturn]] static void start() noexcept { HostFiber* f = t_starting; f->entry(f->argument); __builtin_trap(); }
HostFiber* fiber_from_thread() { return new HostFiber; }
void fiber_end_thread(HostFiber* f) { delete f; }
HostFiber* fiber_create(size_t stack_bytes, void (*entry)(void*), void* argument) {
    const size_t page = size_t(sysconf(_SC_PAGESIZE)), bytes = ((stack_bytes + page - 1) & ~(page - 1)) + page;
    void* memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) return nullptr;
    mprotect(memory, page, PROT_NONE);
    auto* f = new HostFiber;
    f->memory = memory;
    f->bytes = bytes;
    f->entry = entry;
    f->argument = argument;
    auto* top = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(memory) + bytes);
#if defined(__x86_64__)
    top -= 2;
    top[0] = reinterpret_cast<uint64_t>(&start);            // `ret` leaves the stack as after a call
    top[1] = 0;
    top -= 7;
    for (int i = 0; i < 7; ++i) top[i] = 0;
    uint32_t mxcsr; uint16_t control;
    __asm__("stmxcsr %0\n fnstcw %1" : "=m"(mxcsr), "=m"(control));
    top[0] = uint64_t(control) << 32 | mxcsr;
#else
    top -= 22;
    for (int i = 0; i < 22; ++i) top[i] = 0;
    top[11] = reinterpret_cast<uint64_t>(&start);           // x30
    __asm__("mrs %0, fpcr" : "=r"(top[20]));
#endif
    f->top = top;
    return f;
}
void fiber_destroy(HostFiber* f) { munmap(f->memory, f->bytes); delete f; }
void fiber_switch(HostFiber* from, HostFiber* to) {
    void* handled = __cxxabiv1::__cxa_get_globals();
    std::memcpy(from->exceptions, handled, sizeof(from->exceptions));
    std::memcpy(handled, to->exceptions, sizeof(to->exceptions));
    t_starting = to;
    nue_x86_switch_stack(&from->top, to->top);
}
}  // namespace nue::legacy::x86
#endif
