// What every program has linked in besides its own code: the functions of the C library that a compiler calls by itself, and what each console's compiler
// expects. They are written the way such libraries are, with string instructions and vectors, so they are part of what is tested.
#include "guest.h"
typedef u8 Block __attribute__((vector_size(16), aligned(1)));

void* memcpy(void* to, const void* from, usize bytes) {
    u8* d = (u8*)to;
    const u8* s = (const u8*)from;
    if (bytes >= 4096) {
        __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(bytes) : : "memory");
        return to;
    }
    for (; bytes >= 16; bytes -= 16, d += 16, s += 16) *(Block*)d = *(const Block*)s;
    while (bytes--) *d++ = *s++;
    return to;
}
void* memmove(void* to, const void* from, usize bytes) {
    u8* d = (u8*)to;
    const u8* s = (const u8*)from;
    if ((u64)d - (u64)s >= bytes) return memcpy(to, from, bytes);                                         // forwards is right
    d += bytes;
    s += bytes;
    if (bytes >= 4096) {
        --d;
        --s;
        __asm__ volatile("std\n rep movsb\n cld" : "+D"(d), "+S"(s), "+c"(bytes) : : "memory", "cc");
        return to;
    }
    for (; bytes >= 16; bytes -= 16) { d -= 16; s -= 16; *(Block*)d = *(const Block*)s; }
    while (bytes--) *--d = *--s;
    return to;
}
void* memset(void* to, int value, usize bytes) {
    u8* d = (u8*)to;
    if (bytes >= 1024) {
        __asm__ volatile("rep stosb" : "+D"(d), "+c"(bytes) : "a"(value) : "memory");
        return to;
    }
    const Block block = (Block){} + (u8)value;
    for (; bytes >= 16; bytes -= 16, d += 16) *(Block*)d = block;
    while (bytes--) *d++ = (u8)value;
    return to;
}
int memcmp(const void* a, const void* b, usize bytes) {
    const u8 *x = (const u8*)a, *y = (const u8*)b;
    for (; bytes >= 8; bytes -= 8, x += 8, y += 8) {
        u64 v, w;
        __builtin_memcpy(&v, x, 8);
        __builtin_memcpy(&w, y, 8);
        if (v != w) return __builtin_bswap64(v) < __builtin_bswap64(w) ? -1 : 1;
    }
    for (; bytes--; ++x, ++y) if (*x != *y) return *x < *y ? -1 : 1;
    return 0;
}
int bcmp(const void* a, const void* b, usize bytes) { return memcmp(a, b, bytes); }
usize strlen(const char* text) {
    usize n = 0;
    while (text[n]) ++n;
    return n;
}

#if defined(_WIN32)
int _fltused = 1;                                      // the compiler asks for it in every program with floats
// Touches the pages of a large frame one by one, so that Windows gives them. rax: how many bytes; every register stays.
__asm__(".globl __chkstk\n"
        "__chkstk:\n"
        "  pushq %rcx\n  pushq %rax\n  leaq 24(%rsp), %rcx\n"
        "1:cmpq $0x1000, %rax\n  jb 2f\n  subq $0x1000, %rcx\n  testq %rcx, (%rcx)\n  subq $0x1000, %rax\n  jmp 1b\n"
        "2:subq %rax, %rcx\n  testq %rcx, (%rcx)\n  popq %rax\n  popq %rcx\n  retq\n");
void __std_terminate(void) { __builtin_trap(); }       // an exception leaves a destructor
static void* type_info_destroy(void* p, unsigned flags) { (void)flags; return p; }
void* const type_info_table[] __asm__("??_7type_info@@6B@") = {(void*)type_info_destroy};
#else
u64 __stack_chk_guard = 0x5EC2E7ull << 40 | 0xFF0A0D00;                                       // PlayStation 4's compiler protects frames unless told not to
void __stack_chk_fail(void) { put("a frame was written over", 1); __builtin_trap(); }
#endif
