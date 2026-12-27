// A program in C++ that a compiler turns into ARM and Thumb code (guest.cmake), and that the test compiles for itself as well: both must give the same numbers. It has what
// makes code hard to find: switches of every shape, tables of functions, virtual methods, callbacks that are stored and called later, tasks that return the next task,
// a function that never returns, arguments on the stack, a frame whose size is not known. The analysis is told where `run` begins and nothing else.
#if defined(__arm__)                                                    // the test includes these before, and this file inside a namespace
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define NOINLINE __attribute__((noinline))
#if defined(__arm__)
#define ARM_CODE __attribute__((noinline, target("arm")))
#define THUMB_CODE __attribute__((noinline, target("thumb")))
#define GUEST extern "C"
#else
#define ARM_CODE NOINLINE
#define THUMB_CODE NOINLINE
#define GUEST
#endif

static uint32_t g_trace, g_count;
static uint32_t (*g_callback)(uint32_t);
NOINLINE static void trace(uint32_t v) { g_trace = (g_trace << 5 | g_trace >> 27) ^ v; ++g_count; }
[[noreturn]] NOINLINE static void give_up(uint32_t code) {
    for (;;) { g_trace = code; __asm__ volatile("" : : : "memory"); }
}

// ---- switches
struct Step { uint8_t op, a, b, value; };
static const Step kProgram[] = {{0, 0, 0, 7}, {1, 1, 0, 3}, {2, 2, 1, 0}, {3, 3, 2, 0}, {4, 0, 3, 5}, {5, 1, 0, 0}, {6, 2, 1, 2}, {7, 3, 2, 0}, {8, 0, 1, 9}, {9, 1, 2, 0}, {10, 2, 0, 1}, {11, 3, 1, 0},
                                {12, 0, 0, 4}, {13, 1, 1, 0}, {14, 2, 3, 0}, {2, 3, 0, 0}, {15, 0, 0, 0}};
NOINLINE static uint32_t interpret(uint32_t x, uint32_t y) {            // a loop around a large switch
    uint32_t r[4] = {x, y, 1, 2};
    for (const Step* s = kProgram;; ++s) {
        switch (s->op) {
            case 0: r[s->a] += s->value; break;
            case 1: r[s->a] = r[s->b] * s->value; trace(1); break;
            case 2: r[s->a] ^= r[s->b]; break;
            case 3: r[s->a] = r[s->b] >> 3 | r[s->b] << 29; break;
            case 4: r[s->a] -= r[s->b] & s->value; trace(r[0]); break;
            case 5: if (r[s->a] > r[s->b]) r[s->a] = r[s->b]; break;
            case 6: r[s->a] <<= s->value; break;
            case 7: trace(r[s->b]); r[s->a] |= r[s->b]; break;
            case 8: r[s->a] = r[s->b] + s->value * 257u; break;
            case 9: r[s->a] = ~r[s->b]; trace(9); break;
            case 10: r[s->a] = r[s->b] & 0xFFFF00u; break;
            case 11: if (!(r[s->a] & 1)) ++s; break;
            case 12: r[s->a] = uint32_t(int32_t(r[s->b]) >> s->value); break;
            case 13: r[s->a] = r[s->b] * r[s->b]; break;
            case 14: r[s->a] = r[s->b] < 100 ? 5 : 6; trace(r[2]); break;
            case 15: return r[0] ^ r[1] ^ r[2] ^ r[3];
            default: give_up(s->op);
        }
    }
}
NOINLINE static uint32_t by_sign(int32_t n) {                           // the numbers begin below zero
    switch (n) {
        case -3: trace(3); return 30;
        case -2: return g_trace & 0xFF;
        case -1: trace(1); trace(2); return 10;
        case 0: return 1;
        case 1: trace(77); return 11;
        case 2: return g_count & 7;
        case 4: trace(4); return 44;
        case 5: trace(5); return g_trace >> 24;
        default: return 1000;
    }
}
NOINLINE static uint32_t by_byte(const uint8_t* text) {                 // a switch on what was just loaded, in a loop
    uint32_t sum = 0;
    for (; *text; ++text) {
        switch (*text) {
            case 'a': sum += 1; break;
            case 'b': sum ^= 0x55; break;
            case 'c': trace(sum); break;
            case 'd': sum *= 3; break;
            case 'e': sum += g_count; break;
            case 'f': sum = sum << 1 | sum >> 31; break;
            case 'g': sum -= 100; break;
            case ' ': trace(32); break;
            default: sum += *text; break;
        }
    }
    return sum;
}

// ---- tables of functions
static uint32_t op_add(uint32_t a, uint32_t b) { return a + b; }
static uint32_t op_sub(uint32_t a, uint32_t b) { return a - b; }
static uint32_t op_trace(uint32_t a, uint32_t b) { trace(a); trace(b); return g_trace; }
ARM_CODE static uint32_t op_arm(uint32_t a, uint32_t b) { return a * 3 + (b >> 2) + g_count; }
THUMB_CODE static uint32_t op_thumb(uint32_t a, uint32_t b) { trace(b); return (a ^ b) + 17; }
static uint32_t op_first(uint32_t a, uint32_t) { return a; }
using Op = uint32_t (*)(uint32_t, uint32_t);
static const Op kOps[] = {op_add, op_sub, op_trace, op_arm, op_thumb, op_first};
NOINLINE static uint32_t operate(uint32_t which, uint32_t a, uint32_t b) { return kOps[which](a, b); }                      // a jump, and nothing counts
NOINLINE static uint32_t operate_if(uint32_t which, uint32_t a, uint32_t b) { return which < 6 ? kOps[which](b, a) + 1 : 0; }

// ---- virtual methods. Nothing but the tables of the classes names them
struct Shape {
    constexpr explicit Shape(uint32_t s) : size(s) {}
    virtual uint32_t area() const { return size * size; }
    virtual uint32_t corners() const { return 0; }
    virtual void grow(uint32_t by) { size += by; }
    virtual uint32_t kind() const { return 1; }
    uint32_t size;
};
struct Square : Shape {
    using Shape::Shape;
    uint32_t corners() const override { return 4; }
    uint32_t kind() const override { return 2; }
};
struct Star : Shape {
    using Shape::Shape;
    uint32_t area() const override { trace(size); return size * 5; }
    uint32_t corners() const override { return 10; }
    void grow(uint32_t by) override { for (uint32_t n = 0; n < by; ++n) trace(n); size ^= by; }
};
static Shape g_shape(3);
static Square g_square(5);
static Star g_star(7);
static Shape* const kShapes[] = {&g_shape, &g_square, &g_star};
NOINLINE static uint32_t shapes(uint32_t by) {
    uint32_t sum = 0;
    for (Shape* s : kShapes) { s->grow(by & 7); sum = sum * 7 + s->area() + s->corners() * 100 + s->kind(); }
    return sum;
}

// ---- callbacks and tasks
static uint32_t doubles(uint32_t v) { return v * 2; }
static uint32_t counts(uint32_t v) { trace(v); return g_count; }
NOINLINE static void listen(bool first) { g_callback = first ? doubles : counts; }
NOINLINE static uint32_t announce(uint32_t v) { return g_callback ? g_callback(v) + g_callback(v + 1) : 5; }

struct Task { Task (*next)(uint32_t&); };
static Task task_stop(uint32_t& v) { v += 1000; return {nullptr}; }
static Task task_halve(uint32_t& v);
static Task task_grow(uint32_t& v) { v = v * 3 + 1; trace(v); return {v > 5000 ? task_stop : task_halve}; }
static Task task_halve(uint32_t& v) { v >>= 1; return {v & 1 ? task_grow : v > 10 ? task_halve : task_stop}; }
NOINLINE static uint32_t tasks(uint32_t v) {
    for (Task t{task_grow}; t.next;) t = t.next(v);
    return v;
}

// ---- frames
NOINLINE static uint32_t total(uint32_t count, ...) {                   // pushes r0 to r3 before lr
    va_list list;
    va_start(list, count);
    uint32_t sum = 0;
    while (count--) sum = sum * 3 + va_arg(list, uint32_t);
    va_end(list);
    return sum;
}
NOINLINE static uint32_t seven(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, Op f, uint32_t g) { return f(a + b + c + d, e) ^ g; }        // the callback is on the stack
NOINLINE static uint32_t of_any_size(uint32_t n) {
    uint32_t* const room = static_cast<uint32_t*>(__builtin_alloca((n & 15) * 4 + 4));
    for (uint32_t k = 0; k <= (n & 15); ++k) room[k] = k * n;
    uint32_t sum = 0;
    for (uint32_t k = 0; k <= (n & 15); ++k) { trace(room[k]); sum += room[k]; }
    return sum;
}
NOINLINE static uint32_t fib(uint32_t n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static uint32_t odd(uint32_t n);
NOINLINE static uint32_t even(uint32_t n) { return n == 0 ? 1 : odd(n - 1); }
NOINLINE static uint32_t odd(uint32_t n) { return n == 0 ? 0 : even(n - 1); }
NOINLINE static uint32_t sorted(uint32_t seed, bool (*before)(uint32_t, uint32_t)) {
    uint32_t v[12];
    for (uint32_t& x : v) { seed = seed * 1103515245u + 12345u; x = seed >> 16 & 0xFF; }
    for (uint32_t n = 1; n < 12; ++n) for (uint32_t k = n; k && before(v[k], v[k - 1]); --k) { const uint32_t x = v[k]; v[k] = v[k - 1]; v[k - 1] = x; }
    uint32_t sum = 0;
    for (const uint32_t x : v) sum = sum * 31 + x;
    return sum;
}
static bool less(uint32_t a, uint32_t b) { return a < b; }
static bool more(uint32_t a, uint32_t b) { return a > b; }

constexpr uint32_t kTests = 18;
GUEST uint32_t run(uint32_t which, uint32_t a, uint32_t b) {
    static const uint8_t kText[] = "a bad cab fed a deaf cage, and the quick brown fox jumped";
    switch (which) {
        case 0: return interpret(a, b);
        case 1: return by_sign(int32_t(a & 15) - 5);
        case 2: return by_byte(kText + (a & 15));
        case 3: { uint32_t sum = 0; for (uint32_t n = 0; n < 6; ++n) sum = sum * 5 + operate(n, a, b); return sum; }
        case 4: return operate_if(a & 7, a, b);
        case 5: return shapes(a);
        case 6: listen(a & 1); return announce(b);
        case 7: return tasks(a & 0xFFF);
        case 8: return total(6, a, b, 3u, 4u, a, b);
        case 9: return seven(a, b, 1, 2, 3, a & 1 ? op_sub : op_trace, 9);
        case 10: return of_any_size(a);
        case 11: return fib(a & 15);
        case 12: return even(a & 63) * 2 + odd(b & 63);
        case 13: return sorted(a, a & 1 ? less : more);
        case 14: return g_trace;
        case 15: return g_count;
        case 16: return interpret(b, a) + by_sign(int32_t(b & 15) - 5);
        case 17: if (a == 0xFFFFFFFF && b == 0x12345678) give_up(a); return 17;
        default: return 0;
    }
}

#if defined(__arm__)                                                    // what the compiler may call although nobody wrote it
extern "C" {
void* memcpy(void* to, const void* from, size_t n) { for (uint8_t *t = static_cast<uint8_t*>(to), *e = t + n, *f = static_cast<uint8_t*>(const_cast<void*>(from)); t != e;) *t++ = *f++; return to; }
void* memset(void* to, int v, size_t n) { for (uint8_t *t = static_cast<uint8_t*>(to), *e = t + n; t != e;) *t++ = uint8_t(v); return to; }
void __aeabi_memcpy(void* to, const void* from, size_t n) { memcpy(to, from, n); }
void __aeabi_memcpy4(void* to, const void* from, size_t n) { memcpy(to, from, n); }
void __aeabi_memset(void* to, size_t n, int v) { memset(to, v, n); }
void __aeabi_memset4(void* to, size_t n, int v) { memset(to, v, n); }
void __aeabi_memclr(void* to, size_t n) { memset(to, 0, n); }
void __aeabi_memclr4(void* to, size_t n) { memset(to, 0, n); }
}
#endif
