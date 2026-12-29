// setjmp and longjmp: out of deep calls, several times to one place, out of a loop, through a pointer. In a guest both are imports, because their names are
// what the recompiler knows them by; the host program gives them the addresses of setjmp_here and longjmp_here below, as a console finds them in the C
// library's module.
#include "guest.h"

#if defined(GUEST)
typedef struct { u64 words[32]; } __attribute__((aligned(16))) jmp_buf[1];
IMPORT int setjmp(jmp_buf) __attribute__((returns_twice));
IMPORT void longjmp(jmp_buf, int) __attribute__((noreturn));

#if defined(_WIN32)                                    // the buffer in rcx, the value in edx; rsi, rdi and xmm6 to xmm15 belong to the caller too
#define BUFFER "%rcx"
#define VALUE "%edx"
#define MORE(action) \
    action(rsi, 64) action(rdi, 72)
#define VECTORS(store) \
    store(6, 96) store(7, 112) store(8, 128) store(9, 144) store(10, 160) store(11, 176) store(12, 192) store(13, 208) store(14, 224) store(15, 240)
#else
#define BUFFER "%rdi"
#define VALUE "%esi"
#define MORE(action)
#define VECTORS(store)
#endif
#define REGISTERS(action) action(rbx, 0) action(rbp, 8) action(r12, 16) action(r13, 24) action(r14, 32) action(r15, 40) MORE(action)
#define SAVE(name, at) "movq %" #name ", " #at "(" BUFFER ")\n"
#define LOAD(name, at) "movq " #at "(" BUFFER "), %" #name "\n"
#define SAVE_VECTOR(number, at) "movups %xmm" #number ", " #at "(" BUFFER ")\n"
#define LOAD_VECTOR(number, at) "movups " #at "(" BUFFER "), %xmm" #number "\n"

EXPORT __attribute__((naked)) int setjmp_here(jmp_buf buffer) {
    __asm__(REGISTERS(SAVE) VECTORS(SAVE_VECTOR)
            "leaq 8(%rsp), %rax\n movq %rax, 48(" BUFFER ")\n"                  // the stack as it is once this has returned
            "movq (%rsp), %rax\n movq %rax, 56(" BUFFER ")\n"                   // and to where
            "stmxcsr 80(" BUFFER ")\n fnstcw 84(" BUFFER ")\n"
            "xorl %eax, %eax\n retq\n");
}
EXPORT __attribute__((naked)) void longjmp_here(jmp_buf buffer, int value) {
    __asm__(REGISTERS(LOAD) VECTORS(LOAD_VECTOR)
            "ldmxcsr 80(" BUFFER ")\n fldcw 84(" BUFFER ")\n"
            "movl " VALUE ", %eax\n testl %eax, %eax\n jne 1f\n incl %eax\n 1:\n"
            "movq 48(" BUFFER "), %rsp\n jmpq *56(" BUFFER ")\n");
}
#else
#include <setjmp.h>
#endif

static jmp_buf outer, inner;
static int g_came_back;                                // counts what must not happen: a function that goes on after it was left
NOINLINE static void dive(int n, int value) {
    volatile u8 room[64];
    room[n & 63] = (u8)(n * 3);
    if (n == 0) longjmp(outer, value);
    dive(n - 1, value + room[n & 63]);
    ++g_came_back;
}
NOINLINE static u64 search(const u32* numbers, int count, u32 wanted) {                                   // a way out of loops inside loops
    volatile int looked = 0;
    volatile u64 sum = 0;
    if (setjmp(inner)) return sum * 1000 + (u64)looked;
    for (int a = 0; a < count; ++a)
        for (int b = 0; b < count; ++b) {
            ++looked;
            sum += numbers[b];
            if (numbers[a] * numbers[b] == wanted) longjmp(inner, 1);
        }
    return sum;
}
typedef void (*Leave)(jmp_buf, int);
static void leave(jmp_buf buffer, int value) { longjmp(buffer, value); }
static Leave volatile g_leave = leave;

EXPORT void jump_main(u64 seed) {
    volatile int round = 0;
    volatile u64 h = seed;
    volatile double kept = 1.5;
    switch (setjmp(outer)) {
    case 0: h = h * 31 + 1; break;
    case 1: h = h * 31 + 2; break;
    case 7: h = h * 31 + 3; break;
    default: h = h * 31 + 4; break;
    }
    kept = kept * 1.25 + round;
    if (++round <= 6) dive(round * 5, round);
    if (round == 7) longjmp(outer, 0);                 // which arrives as 1
    if (round == 8) g_leave(outer, 7);
    put("jumps", h);
    put("rounds", (u64)round);
    put("kept", (u64)(kept * 1024));
    static const u32 numbers[] = {3, 5, 7, 11, 13, 17, 19, 23};
    for (u32 wanted = 21; wanted < 400; wanted += 100) put("search", search(numbers, 8, wanted));
    put("found", search(numbers, 8, 13 * 19));
    put("came back", (u64)g_came_back);
}
