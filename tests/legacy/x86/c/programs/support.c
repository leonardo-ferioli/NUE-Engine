// What the compiler calls without being asked, in a program without a C library: copies, and the divisions of 64 bits. Their arguments and names are the compiler's.
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;

int _fltused = 0;

void* memcpy(void* to, const void* from, u32 n) {
    void* const begin = to;
    const u32 rest = n & 3;
    n >>= 2;
    __asm__ __volatile__("rep movsl\n movl %[rest], %%ecx\n rep movsb" : "+D"(to), "+S"(from), "+c"(n) : [rest] "r"(rest) : "memory");
    return begin;
}
void* memset(void* to, int v, u32 n) {
    void* const begin = to;
    __asm__ __volatile__("rep stosb" : "+D"(to), "+c"(n) : "a"(v) : "memory");
    return begin;
}
void* memmove(void* to, const void* from, u32 n) {
    if ((u32)to - (u32)from >= n) return memcpy(to, from, n);
    unsigned char* t = (unsigned char*)to + n - 1;
    const unsigned char* f = (const unsigned char*)from + n - 1;
    __asm__ __volatile__("std\n rep movsb\n cld" : "+D"(t), "+S"(f), "+c"(n) : : "memory", "cc");
    return to;
}
int memcmp(const void* a, const void* b, u32 n) {
    int r;
    __asm__ __volatile__("xorl %%eax, %%eax\n cmpl %%eax, %%eax\n repe cmpsb\n je 1f\n sbbl %%eax, %%eax\n orl $1, %%eax\n 1:" : "=&a"(r), "+S"(a), "+D"(b), "+c"(n) : : "memory", "cc");
    return r;
}

// One bit at a time: no division of 64 bits may stand here.
static u64 divide(u64 a, u64 b, u64* rest) {
    u64 q = 0, r = 0;
    for (int n = 0; n < 64; ++n) {
        const u32 out = (u32)(r >> 63);
        r = r << 1 | a >> 63;
        a <<= 1;
        q <<= 1;
        if (out || r >= b) { r -= b; q |= 1; }
    }
    *rest = r;
    return q;
}
static u64 size_of(i64 v) { return v < 0 ? 0 - (u64)v : (u64)v; }

#define NAMED(name) __attribute__((stdcall)) __asm__(name)
u64 unsigned_quotient(u64 a, u64 b) NAMED("__aulldiv");
u64 unsigned_rest(u64 a, u64 b) NAMED("__aullrem");
i64 quotient(i64 a, i64 b) NAMED("__alldiv");
i64 rest(i64 a, i64 b) NAMED("__allrem");

__attribute__((stdcall)) u64 unsigned_quotient(u64 a, u64 b) { u64 r; return divide(a, b, &r); }
__attribute__((stdcall)) u64 unsigned_rest(u64 a, u64 b) { u64 r; divide(a, b, &r); return r; }
__attribute__((stdcall)) i64 quotient(i64 a, i64 b) { u64 r; const u64 q = divide(size_of(a), size_of(b), &r); return (a < 0) != (b < 0) ? (i64)(0 - q) : (i64)q; }
__attribute__((stdcall)) i64 rest(i64 a, i64 b) { u64 r; divide(size_of(a), size_of(b), &r); return a < 0 ? (i64)(0 - r) : (i64)r; }
