// A program in C++ that a compiler turns into 64-bit ARM code in several ways (guest.cmake), and that the test compiles for itself as well: both must give the same numbers. It
// has what makes code hard to find: switches of every shape, tables of functions, virtual methods, callbacks, a function that never returns, code that only an exception
// gets to, a frame whose size is not known, setjmp. No floating point: this is about where code is.
#if defined(COMPILED_GUEST)                                             // the test includes these before, and this file inside a namespace
#include <stddef.h>
#include <stdint.h>
#define GUEST extern "C"
#else
#define GUEST
#endif
#define NOINLINE __attribute__((noinline))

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
enum class Kind : uint64_t { None, One, Two, Three, Four, Five, Six };
NOINLINE static uint32_t by_wide(Kind k, uint32_t v) {                  // a number of 64 bits, and a switch inside another
    switch (k) {
        case Kind::None: return 1;
        case Kind::One: trace(v); return 2;
        case Kind::Two:
            switch (v & 7) {
                case 0: trace(10); return 3;
                case 1: return 4 + g_count;
                case 2: trace(11); trace(12); return 5;
                case 3: return v * 9;
                case 4: trace(13); return 7;
                case 5: return v >> 2;
                default: return 8;
            }
        case Kind::Three: return v + 7;
        case Kind::Four: trace(v + 1); return v ^ 0x1234;
        case Kind::Five: return v / 3;
        case Kind::Six: trace(6); return v % 11;
    }
    return 0;
}
#define LONG_CASE(n) case n: for (uint32_t k = 0; k < (v & 3); ++k) { trace(v * n + k); if (g_trace & 0x400) v = v * 7 + n; else v ^= g_trace >> (n & 15); trace(v - n); } return v + n * 31u;
NOINLINE static uint32_t far_apart(uint32_t which, uint32_t v) {        // more code than distances of one byte reach
    switch (which) {
        LONG_CASE(0) LONG_CASE(1) LONG_CASE(2) LONG_CASE(3) LONG_CASE(4) LONG_CASE(5) LONG_CASE(6) LONG_CASE(7) LONG_CASE(8) LONG_CASE(9) LONG_CASE(10) LONG_CASE(11)
        LONG_CASE(12) LONG_CASE(13) LONG_CASE(14) LONG_CASE(15) LONG_CASE(16) LONG_CASE(17) LONG_CASE(18) LONG_CASE(19) LONG_CASE(20) LONG_CASE(21) LONG_CASE(22) LONG_CASE(23)
        default: return v;
    }
}
NOINLINE static uint32_t labels(const uint8_t* code, uint32_t v) {      // goto *labels[*code++]: nothing counts them
    static const void* const kLabels[] = {&&add, &&twice, &&flip, &&note, &&end};
    goto *kLabels[*code++];
add: v += 3; goto *kLabels[*code++];
twice: v *= 2; goto *kLabels[*code++];
flip: v = ~v; goto *kLabels[*code++];
note: trace(v); goto *kLabels[*code++];
end: return v;
}

// ---- tables of functions
static uint32_t op_add(uint32_t a, uint32_t b) { return a + b; }
static uint32_t op_sub(uint32_t a, uint32_t b) { return a - b; }
static uint32_t op_trace(uint32_t a, uint32_t b) { trace(a); trace(b); return g_trace; }
static uint32_t op_first(uint32_t a, uint32_t) { return a; }
using Op = uint32_t (*)(uint32_t, uint32_t);
static const Op kOps[] = {op_add, op_sub, op_trace, op_first};
NOINLINE static uint32_t operate(uint32_t which, uint32_t a, uint32_t b) { return kOps[which](a, b); }                      // a jump, and nothing counts
NOINLINE static uint32_t operate_if(uint32_t which, uint32_t a, uint32_t b) { return which < 4 ? kOps[which](b, a) + 1 : 0; }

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

// ---- callbacks, frames
static uint32_t doubles(uint32_t v) { return v * 2; }
static uint32_t counts(uint32_t v) { trace(v); return g_count; }
NOINLINE static void listen(bool first) { g_callback = first ? doubles : counts; }
NOINLINE static uint32_t announce(uint32_t v) { return g_callback ? g_callback(v) + g_callback(v + 1) : 5; }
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

// ---- what only an exception gets to: destructors, and a catch. Nothing throws while this runs, and the code is there all the same
struct Guard {
    explicit Guard(uint32_t v) : value(v) { trace(v); }
    NOINLINE ~Guard() { trace(value + 1); }
    uint32_t value;
};
static uint32_t (*volatile g_unknown)(uint32_t);                        // stays 0, and no compiler may know: it would see that nothing throws, and drop what is there for exceptions
NOINLINE static uint32_t may_throw(uint32_t v) {
    uint32_t (*f)(uint32_t) = g_unknown;
    __asm__ volatile("" : "+r"(f));
    return f ? f(v) : v + g_count;
}
NOINLINE static uint32_t guarded(uint32_t v) {
    const Guard outer(v);
    try {
        const Guard inner(v ^ 5);
        v = may_throw(v & 0xFFFF);
        if (v & 1) v += may_throw(v & 0xFF);
    } catch (...) {
        trace(0xBAD);
        v = 13;
    }
    return v + may_throw(3);
}

constexpr uint32_t kTests = 17;
GUEST uint32_t run(uint32_t which, uint32_t a, uint32_t b) {
    static const uint8_t kText[] = "a bad cab fed a deaf cage, and the quick brown fox jumped";
    static const uint8_t kCode[] = {0, 1, 3, 2, 0, 3, 1, 4};
    switch (which) {
        case 0: return interpret(a, b);
        case 1: return by_sign(int32_t(a & 15) - 5);
        case 2: return by_byte(kText + (a & 15));
        case 3: { uint32_t sum = 0; for (uint32_t n = 0; n < 4; ++n) sum = sum * 5 + operate(n, a, b); return sum; }
        case 4: return operate_if(a & 7, a, b);
        case 5: return shapes(a);
        case 6: listen(a & 1); return announce(b);
        case 7: return by_wide(Kind(a & 7), b);
        case 8: return far_apart(a & 31, b);
        case 9: return labels(kCode + (a & 7), b);
        case 10: return of_any_size(a);
        case 11: return fib(a & 15);
        case 12: return even(a & 63) * 2 + odd(b & 63);
        case 13: return guarded(b);
        case 14: return g_trace;
        case 15: return g_count;
        case 16: if (a == 0xFFFFFFFF && b == 0x12345678) give_up(a); return 17;
        default: return 0;
    }
}

#if defined(COMPILED_GUEST)                                             // what the compiler calls although nobody wrote it. No exception is thrown, so these are never run
extern "C" {
void* memcpy(void* to, const void* from, size_t n) { for (uint8_t *t = static_cast<uint8_t*>(to), *e = t + n, *f = static_cast<uint8_t*>(const_cast<void*>(from)); t != e;) *t++ = *f++; return to; }
void* memset(void* to, int v, size_t n) { for (uint8_t *t = static_cast<uint8_t*>(to), *e = t + n; t != e;) *t++ = uint8_t(v); return to; }
[[noreturn]] void _Unwind_Resume(void*) { for (;;) __asm__ volatile(""); }
int __gxx_personality_v0() { return 0; }
void* __cxa_begin_catch(void* e) { return e; }
void __cxa_end_catch() {}
}
[[noreturn]] void std_terminate_of_the_guest() __asm__("_ZSt9terminatev");
void std_terminate_of_the_guest() { for (;;) __asm__ volatile(""); }
#endif
