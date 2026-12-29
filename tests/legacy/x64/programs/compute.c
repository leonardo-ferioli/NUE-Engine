// Ordinary C, a subject per function, every result reported as a number. The recompiled program has to report what this one does when it is compiled for this
// machine. Floats and vectors are in compute_floats.c, `long double` in long_double.c.
#include "compute.h"

typedef unsigned __int128 u128;
typedef __int128 s128;

u64 compute_state;

API u64 compute_hash(const void* data, usize bytes) {
    const u8* p = (const u8*)data;
    u64 h = 0xCBF29CE484222325ull;
    for (usize i = 0; i < bytes; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

// ---------------------------------------------------------------------------------------------------- integers
API u32 compute_bits(u64 v) {                          // counts and searches, on values that are not 0
    const u64 one = v | 1u << 5;
    return (u32)__builtin_popcountll(v) * 4096u + (u32)__builtin_clzll(one) * 64u + (u32)__builtin_ctzll(one) + (u32)__builtin_popcount((u32)v)
         + (u32)__builtin_clz((u32)one) + (u32)__builtin_ctz((u32)one) + (u32)__builtin_parityll(v) + (__builtin_bitreverse32((u32)v) >> 11);
}
static void integers(void) {
    u64 h = 1, wrapped = 0;
    for (int i = 0; i < 3000; ++i) {
        const u64 r = next(), q = next();
        const u32 n = (u32)(q & 63);
        const s64 a = (s64)r >> (q & 31), b = ((s64)(q >> 37) - (1 << 26)) * 4 + 2;                     // never 0 or -1
        const s32 c = (s32)r, d = ((s32)(q & 0xFFFF) - 40000) * 4 + 2;
        const s16 e = (s16)(r >> 16), f = (s16)((q >> 20 & 0xFFF) * 4 + 2);
        const s8 g = (s8)(r >> 8), k = (s8)((q >> 9 & 15) * 4 + 2);
        h = mix(h, (u64)(a / b)); h = mix(h, (u64)(a % b)); h = mix(h, r / (q >> 40 | 1)); h = mix(h, r % (q >> 33 | 1));
        h = mix(h, (u64)(s64)(c / d)); h = mix(h, (u64)(s64)(c % d)); h = mix(h, (u32)r / ((u32)q | 1)); h = mix(h, (u32)r % ((u32)(q >> 50) | 1));
        h = mix(h, (u64)(s64)(e / f)); h = mix(h, (u64)(s64)(e % f)); h = mix(h, (u64)(s64)(g / k)); h = mix(h, (u64)(s64)(g % k));
        h = mix(h, (u8)r / ((u8)q | 1)); h = mix(h, (u16)r % ((u16)q | 1));
        h = mix(h, r / 10); h = mix(h, r % 1000); h = mix(h, (u64)(a / -7)); h = mix(h, (u64)(s64)(c % 17));
        h = mix(h, (u32)r / 641); h = mix(h, (u64)(a / 8));
        h = mix(h, r << n | r >> (-n & 63)); h = mix(h, (u32)r >> (n & 31) | (u32)r << (-n & 31)); h = mix(h, (u16)((u16)r << 5 | (u16)r >> 11));
        h = mix(h, (u64)(a >> n)); h = mix(h, (u64)(s64)(c >> (n & 31))); h = mix(h, compute_bits(r));
        h = mix(h, __builtin_bswap64(r) ^ __builtin_bswap32((u32)q) ^ __builtin_bswap16((u16)r));
        s32 narrow; s64 wide; u32 carried; u64 far_out;
        wrapped += __builtin_add_overflow(c, (s32)q, &narrow); h = mix(h, (u64)(s64)narrow);
        wrapped += (u64)__builtin_mul_overflow(a, b, &wide) << 16; h = mix(h, (u64)wide);
        wrapped += (u64)__builtin_sub_overflow((u32)r, (u32)q, &carried) << 32; h = mix(h, carried);
        wrapped += (u64)__builtin_mul_overflow(r, q, &far_out) << 48; h = mix(h, far_out);
        h = mix(h, a < b ? (u64)a : (u64)b); h = mix(h, (u32)c > (u32)d ? r : q); h = mix(h, (u64)((c < d) + (e >= f) * 2 + (g != k) * 4));
    }
    put("integers", h);
    put("wrapped", wrapped);
}

// ---------------------------------------------------------------------------------------------------- loops
static u8 composite[20000];
static u32 table_of_crc[256];
API u64 compute_gcd(u64 a, u64 b) { while (b) { const u64 t = a % b; a = b; b = t; } return a; }
API u32 compute_queens(u32 all, u32 columns, u32 left, u32 right) {
    if (columns == all) return 1;
    u32 count = 0;
    for (u32 free_places = all & ~(columns | left | right); free_places;) {
        const u32 place = free_places & (0u - free_places);
        free_places ^= place;
        count += compute_queens(all, columns | place, (left | place) << 1, (right | place) >> 1);
    }
    return count;
}
API u32 compute_ackermann(u32 m, u32 n) {
    if (m == 0) return n + 1;
    return n == 0 ? compute_ackermann(m - 1, 1) : compute_ackermann(m - 1, compute_ackermann(m, n - 1));
}
static void loops(void) {
    u32 primes = 0;
    for (u32 i = 2; i < sizeof composite; ++i) {
        if (composite[i]) continue;
        ++primes;
        for (u32 k = i * i; i < 142 && k < sizeof composite; k += i) composite[k] = 1;
    }
    put("primes", primes);
    for (u32 i = 0; i < 256; ++i) {
        u32 v = i;
        for (int k = 0; k < 8; ++k) v = v & 1 ? v >> 1 ^ 0xEDB88320u : v >> 1;
        table_of_crc[i] = v;
    }
    u32 crc = ~0u;
    for (u32 i = 0; i < sizeof composite; ++i) crc = table_of_crc[(crc ^ composite[i]) & 0xFF] ^ crc >> 8;
    put("crc", ~crc);
    u64 longest = 0;
    for (u64 start = 1; start < 3000; ++start) {
        u64 steps = 0;
        for (u64 v = start; v != 1; ++steps) v = v & 1 ? v * 3 + 1 : v / 2;
        if (steps > longest >> 32) longest = steps << 32 | start;
    }
    put("collatz", longest);
    u64 h = 0;
    for (int i = 0; i < 500; ++i) { const u64 a = next() >> 20, b = next() >> 30 | 1; h = mix(h, compute_gcd(a, b)); }
    put("gcd", h);
    put("queens", compute_queens(0xFF, 0, 0, 0));
    put("ackermann", compute_ackermann(2, 300));
}

// ---------------------------------------------------------------------------------------------------- switches
API u64 compute_execute(const u8* code, u64 a, u64 b) {                                                 // twelve cases in a row: a table
    u64 memory[4] = {a, b, 0, 0}, count = 0;
    for (u32 at = 0;;) {
        ++count;
        switch (code[at++]) {
        case 0: return mix(a ^ b, count) ^ memory[1];
        case 1: a += b; break;
        case 2: b -= a; break;
        case 3: a *= b | 1; break;
        case 4: a ^= b >> 3; break;
        case 5: b = b << (code[at] & 63) | 1; ++at; break;
        case 6: { const u64 t = a; a = b; b = t; break; }
        case 7: a = memory[code[at] & 3]; ++at; break;
        case 8: memory[code[at] & 3] = a; ++at; break;
        case 9: { const u8 back = code[at++]; if (++memory[2] < 50) at -= back; break; }
        case 10: a = ~a; break;
        case 11: b ^= a + count; break;
        default: return ~0ull;
        }
    }
}
API u32 compute_sparse(u32 v) {                                                                          // far apart: comparisons
    switch (v) {
    case 1: return 10;
    case 7: return 70;
    case 100: case 101: return 1000;
    case 5000: return 5;
    case 70000: return 7;
    case 0x7FFFFFFF: return 31;
    case 0xFFFFFFFF: return 32;
    default: return v % 9;
    }
}
API const char* compute_name(int day) {                                                                  // only values: a table of them
    switch (day) {
    case 0: return "sunday";
    case 1: return "monday";
    case 2: return "tuesday";
    case 3: return "wednesday";
    case 4: return "thursday";
    case 5: return "friday";
    case 6: return "saturday";
    default: return "no day";
    }
}
API u32 compute_unrolled(const u8* p, u32 n) {                                                           // jumps into the middle of a loop; n is not 0
    u32 sum = 0, rounds = (n + 7) / 8;
    switch (n & 7) {
    case 0: do { sum = sum * 31 + *p++;
    case 7: sum = sum * 31 + *p++;
    case 6: sum = sum * 33 + *p++;
    case 5: sum = sum * 31 ^ *p++;
    case 4: sum = sum * 37 + *p++;
    case 3: sum = sum * 31 - *p++;
    case 2: sum = sum * 41 + *p++;
    case 1: sum = sum * 31 + *p++;
            } while (--rounds > 0);
    }
    return sum;
}
API s32 compute_classes(s32 kind, s32 v) {                                                               // one switch inside another, cases that share code
    switch (kind) {
    case -3: v += 1; break;
    case -2: v -= 2;                                                                                     // and goes on
    case -1: v *= 3; break;
    case 0:
        switch (v & 7) {
        case 0: v = 5; break;
        case 1: v ^= 9; break;
        case 2: case 3: v += 11; break;
        case 4: v = -v; break;
        case 5: v -= 17; break;
        case 6: v *= 2; break;
        default: v = 1;
        }
        break;
    case 1: case 2: case 3: v ^= kind; break;
    case 4: v = v / 3; break;
    case 5: return -1;
    default: v = 0;
    }
    return v * 2 + 1;
}
static void switches(void) {
    static const u8 program[] = {11, 1, 2, 3, 4, 5, 7, 6, 10, 8, 3, 7, 0, 1, 9, 16, 0};
    const u64 a = next(), b = next();                  // not in the call: which of two arguments comes first is not the same for the two consoles
    u64 h = compute_execute(program, a, b);
    put("execute", h);
    static const u8 stray[] = {1, 12};
    put("stray", compute_execute(stray, 1, 2));
    static const u32 values[] = {1, 7, 100, 101, 5000, 70000, 0x7FFFFFFF, 0xFFFFFFFF, 5, 0};
    for (u32 i = 0; i < 10; ++i) h = mix(h, compute_sparse(values[i]));
    for (int i = -1; i < 9; ++i) h = mix(h, strlen(compute_name(i)) * 256 + (u8)compute_name(i)[2]);
    u8 bytes[40];
    for (u32 i = 0; i < sizeof bytes; ++i) bytes[i] = (u8)next();
    for (u32 n = 1; n <= sizeof bytes; ++n) h = mix(h, compute_unrolled(bytes, n));
    for (s32 kind = -5; kind < 8; ++kind) for (s32 v = -4; v < 9; ++v) h = mix(h, (u64)(s64)compute_classes(kind, v));
    put("switches", h);
}

// ---------------------------------------------------------------------------------------------------- structures by value, `...`
typedef struct { s32 x, y; } Pair;                     // PlayStation 4: one register. Windows: one register
typedef struct { s32 v[3]; } Three;                    //                two                     a pointer to a copy
typedef struct { double re, im; } Complex;             //                two vector registers    a pointer
typedef struct { double weight; s64 count; } Mixed;    //                one of each             a pointer
typedef struct { float a, b, c; } Color;               //                two vector registers    a pointer
typedef struct { s64 v[5]; u8 tag; } Large;            //                on the stack            a pointer
typedef struct { u32 low : 5; s32 middle : 11; u32 high : 16; } Fields;
API Pair compute_pair(Pair a, Pair b) { const Pair r = {a.x + b.y, a.y - b.x}; return r; }
API Three compute_three(Three a, s32 k) { const Three r = {{a.v[0] * k, a.v[1] + k, a.v[2] - k}}; return r; }
API Complex compute_complex(Complex a, Complex b) { const Complex r = {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re}; return r; }
API Mixed compute_mixed(Mixed a, double by, Mixed b) { const Mixed r = {a.weight * by + b.weight, a.count - b.count}; return r; }
API Color compute_color(Color a, Color b, float t) { const Color r = {a.a + (b.a - a.a) * t, a.b + (b.b - a.b) * t, a.c + (b.c - a.c) * t}; return r; }
API Large compute_large(Large a, s64 k, Large b) {
    Large r;
    for (int i = 0; i < 5; ++i) r.v[i] = a.v[i] * k + b.v[4 - i];
    r.tag = (u8)(a.tag + b.tag);
    return r;
}
API Fields compute_fields(Fields f, s32 by) { f.low += (u32)by; f.middle -= by; f.high ^= 0x5A5Au; return f; }
API double compute_many(s32 a, double b, s64 c, float d, u8 e, double f, u16 g, s8 h, double i, s32 j, float k, s64 l, double m, double n, double o, double p,
                        float q, double r) {
    return a + b * 2 + (double)c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10 + k * 11 + (double)l * 12 + m * 13 + n * 14 + o * 15 + p * 16
         + q * 17 + r * 18;
}
API double compute_variadic(const char* kinds, ...) {
    __builtin_va_list list, again;
    __builtin_va_start(list, kinds);
    __builtin_va_copy(again, list);
    double total = 0;
    for (const char* k = kinds; *k; ++k)
        switch (*k) {
        case 'i': total += __builtin_va_arg(list, int); break;
        case 'l': total += (double)__builtin_va_arg(list, s64); break;
        case 'd': total = total * 2 + __builtin_va_arg(list, double); break;
        case 'p': total -= *__builtin_va_arg(list, const s32*); break;
        case 'c': { const Complex c = __builtin_va_arg(list, Complex); total += c.re - c.im; break; }
        }
    __builtin_va_end(list);
    total += __builtin_va_arg(again, int);
    __builtin_va_end(again);
    return total;
}
static void structures(void) {
    u64 h = 0;
    for (int i = 0; i < 50; ++i) {
        const s32 k = (s32)(next() & 0xFFFF) - 30000;
        const Pair a = {k, k * 3}, b = {i, -i}, c = compute_pair(a, compute_pair(b, a));
        const Three d = {{k, i, k ^ i}}, e = compute_three(compute_three(d, 3), i);
        const Complex f = {k / 16.0, i / 4.0}, g = compute_complex(f, compute_complex(f, f));
        const Mixed m = {k * 0.25, k}, o = compute_mixed(m, 1.5, compute_mixed(m, i, m));
        const Color p = {k * 0.5f, (float)i, 1.25f}, q = {1, 2, 3}, r = compute_color(p, q, 0.375f);
        Large s = {{k, i, 3, -k, 7}, (u8)i};
        s = compute_large(s, 5, compute_large(s, -3, s));
        const Fields t = compute_fields(compute_fields((Fields){(u32)i & 31, i * 7, (u32)k & 0xFFFF}, i), 3);
        h = mix(h, (u64)(s64)c.x); h = mix(h, (u64)(s64)c.y);
        for (int n = 0; n < 3; ++n) h = mix(h, (u64)(s64)e.v[n]);
        h = mix(h, bits_of(g.re + 0.0)); h = mix(h, bits_of(g.im + 0.0)); h = mix(h, bits_of(o.weight + 0.0)); h = mix(h, (u64)o.count);
        h = mix(h, bits_of_float(r.a + 0.0f)); h = mix(h, bits_of_float(r.b + 0.0f)); h = mix(h, bits_of_float(r.c + 0.0f));
        for (int n = 0; n < 5; ++n) h = mix(h, (u64)s.v[n]);
        h = mix(h, s.tag); h = mix(h, t.low * 65536u + t.high); h = mix(h, (u64)(s64)t.middle);
        h = mix(h, bits_of(compute_many(k, i, k * 5ll, 1.5f, (u8)i, 2.25, (u16)k, (s8)i, 0.5, -i, 3.5f, -k, 1, 2, 3, k, 5.5f, 6)));
    }
    put("structures", h);
    const s32 behind = 77;
    const Complex c = {3.5, 1.25};
    put("variadic", bits_of(compute_variadic("iildiilp" "dc" "ddddddddd" "ici", 1, 2, (s64)-3, 4.5, 5, 6, (s64)7, &behind, 0.125, c,
                                             1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.5, 10, c, 11)));
}

// ---------------------------------------------------------------------------------------------------- pointers to functions
typedef s32 (*Compare)(const void* a, const void* b);
static s32 by_number(const void* a, const void* b) { const u32 x = *(const u32*)a, y = *(const u32*)b; return (x > y) - (x < y); }
static s32 by_weight(const void* a, const void* b) {
    const double x = ((const Mixed*)a)->weight, y = ((const Mixed*)b)->weight;
    return x < y ? 1 : x > y ? -1 : 0;
}
API void compute_sort(void* base, usize count, usize size, Compare compare) {                            // a heap, elements of any size
    u8* const p = (u8*)base;
    u8 t[64];
    for (usize start = count / 2, end = count; end > 1;) {
        if (start) --start;
        else { --end; memcpy(t, p, size); memcpy(p, p + end * size, size); memcpy(p + end * size, t, size); }
        for (usize root = start, child; (child = root * 2 + 1) < end; root = child) {
            if (child + 1 < end && compare(p + child * size, p + (child + 1) * size) < 0) ++child;
            if (compare(p + root * size, p + child * size) >= 0) break;
            memcpy(t, p + root * size, size); memcpy(p + root * size, p + child * size, size); memcpy(p + child * size, t, size);
        }
    }
}
static u64 op_add(u64 a, u64 b) { return a + b; }
static u64 op_xor(u64 a, u64 b) { return a ^ b * 5; }
static u64 op_turn(u64 a, u64 b) { return a << (b & 31) | a >> (64 - (b & 31)) % 64; }
static u64 op_gcd(u64 a, u64 b) { return compute_gcd(a, b | 1); }
static u64 (*const operations[])(u64, u64) = {op_add, op_xor, op_turn, op_gcd, compute_gcd};
typedef struct Shape Shape;
typedef struct { const char* name; double (*area)(const Shape*); void (*grow)(Shape*, double); } ShapeKind;
struct Shape { const ShapeKind* kind; double a, b; };
static double area_of_box(const Shape* s) { return s->a * s->b; }
static double area_of_disc(const Shape* s) { return s->a * s->a * 3.0; }
static void grow_box(Shape* s, double by) { s->a += by; s->b += by; }
static void grow_disc(Shape* s, double by) { s->a *= by; }
static const ShapeKind kinds[2] = {{"box", area_of_box, grow_box}, {"disc", area_of_disc, grow_disc}};
static void pointers(void) {
    static u32 numbers[1000];
    static Mixed records[300];
    for (int i = 0; i < 1000; ++i) numbers[i] = (u32)next();
    compute_sort(numbers, 1000, sizeof numbers[0], by_number);
    for (int i = 1; i < 1000; ++i) if (numbers[i - 1] > numbers[i]) put("not sorted", (u64)i);
    put("numbers", compute_hash(numbers, sizeof numbers));
    for (int i = 0; i < 300; ++i) { records[i].weight = (double)(next() >> 20) / 1024.0; records[i].count = i; }
    compute_sort(records, 300, sizeof records[0], by_weight);
    put("records", compute_hash(records, sizeof records));
    u64 a = next(), b = next();
    for (int i = 0; i < 200; ++i) { const u64 t = operations[(a ^ b) % 5](a, b); a = b; b = t ^ (u64)i; }
    put("operations", a ^ b);
    Shape shapes[8];
    double area = 0;
    for (int i = 0; i < 8; ++i) { const Shape s = {&kinds[next() & 1], i + 0.5, i + 1.5}; shapes[i] = s; }
    for (int i = 0; i < 40; ++i) { Shape* s = &shapes[i % 8]; s->kind->grow(s, 1.125); area += s->kind->area(s) + (u8)s->kind->name[0]; }
    put("shapes", bits_of(area));
}

// ---------------------------------------------------------------------------------------------------- 128 bits
API u128 compute_multiply(u128 a, u128 b) { return a * b + (a >> 64); }
API u128 compute_shift(u128 v, u32 n) { return v << (n & 127) ^ v >> (n * 7 & 127) ^ (u128)((s128)v >> (n * 3 & 127)); }
API u128 compute_divide(u128 n, u128 d, u128* rest) {
    u128 q = 0, r = 0;
    for (int i = 127; i >= 0; --i) { r = r << 1 | (n >> i & 1); q <<= 1; if (r >= d) { r -= d; q |= 1; } }
    *rest = r;
    return q;
}
static u128 next_wide(void) { const u64 high = next(), low = next(); return (u128)high << 64 | low; }
static void wide(void) {
    u128 v = next_wide();
    u64 h = 0;
    for (u32 i = 0; i < 200; ++i) {
        const u128 w = next_wide(), sum = v + w, difference = v - w, product = compute_multiply(v, w), moved = compute_shift(w, i);
        h = mix(h, (u64)sum); h = mix(h, (u64)(sum >> 64)); h = mix(h, (u64)difference); h = mix(h, (u64)(difference >> 64));
        h = mix(h, (u64)product); h = mix(h, (u64)(product >> 64)); h = mix(h, (u64)moved); h = mix(h, (u64)(moved >> 64));
        h = mix(h, (u64)((v < w) + ((s128)v < (s128)w) * 2 + (v == w) * 4 + ((u64)v == (u64)w) * 8));
        const s64 a = (s64)next(), b = (s64)next();
        h = mix(h, (u64)(((s128)a * b) >> 64)); h = mix(h, (u64)(((u128)(u64)a * (u64)b) >> 64));
        v ^= product;
    }
    put("wide", h);
    u128 rest;
    const u128 q = compute_divide(v, (u128)next() << 20 | 1, &rest);
    put("quotient", (u64)q ^ (u64)(q >> 64)); put("rest", (u64)rest ^ (u64)(rest >> 64));
}

// ---------------------------------------------------------------------------------------------------- text
API u32 compute_print(char* to, u64 v, u32 base) {
    char t[65];
    u32 n = 0, length = 0;
    do { t[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % base]; v /= base; } while (v);
    while (n) to[length++] = t[--n];
    to[length] = 0;
    return length;
}
API u64 compute_parse(const char* text, u32 base) {
    u64 v = 0;
    for (; *text; ++text) v = v * base + (u64)(*text <= '9' ? *text - '0' : *text - 'a' + 10);
    return v;
}
API void compute_reverse_words(char* text) {
    usize n = strlen(text);
    for (usize i = 0; i < n / 2; ++i) { const char t = text[i]; text[i] = text[n - 1 - i]; text[n - 1 - i] = t; }
    for (char *word = text, *end; *word; word = *end ? end + 1 : end) {
        for (end = word; *end && *end != ' '; ++end) {}
        for (char *a = word, *b = end - 1; a < b; ++a, --b) { const char t = *a; *a = *b; *b = t; }
    }
}
static void text(void) {
    char line[256];
    u64 h = 0;
    for (u32 i = 0; i < 100; ++i) {
        const u64 v = next() >> (i & 63);
        const u32 base = 2 + i % 35, n = compute_print(line, v, base);
        h = mix(h, compute_hash(line, n));
        if (compute_parse(line, base) != v || strlen(line) != n) put("not read back", i);
    }
    put("printed", h);
    char words[] = "the quick brown fox jumps over the lazy dog";
    compute_reverse_words(words);
    put("reversed", compute_hash(words, sizeof words));
    const char *const list[] = {"alpha", "alphabet", "beta", "alpha", ""};
    u32 order = 0;
    for (int i = 0; i < 5; ++i) for (int k = 0; k < 5; ++k) {
        const usize a = strlen(list[i]), b = strlen(list[k]);
        const int r = memcmp(list[i], list[k], a < b ? a : b);
        order = order * 3 + (u32)(r < 0 ? 0 : r > 0 ? 2 : a < b ? 0 : a > b ? 2 : 1);
    }
    put("order", order);
}

// ---------------------------------------------------------------------------------------------------- atomics
static u8 shared8; static u16 shared16; static u32 shared32; static u64 shared64;
#define EVERY_OPERATION(object, type) do { \
        h = mix(h, __atomic_fetch_add(&object, (type)v, __ATOMIC_SEQ_CST)); h = mix(h, __atomic_sub_fetch(&object, (type)(v >> 7), __ATOMIC_ACQ_REL)); \
        h = mix(h, __atomic_fetch_and(&object, (type)(v | 85), __ATOMIC_RELAXED)); h = mix(h, __atomic_fetch_or(&object, (type)(v >> 3), __ATOMIC_SEQ_CST)); \
        h = mix(h, __atomic_xor_fetch(&object, (type)(v >> 11), __ATOMIC_SEQ_CST)); \
        h = mix(h, __atomic_fetch_nand(&object, (type)(v >> 13), __ATOMIC_SEQ_CST)); \
        h = mix(h, __atomic_exchange_n(&object, (type)(v * 3), __ATOMIC_SEQ_CST)); \
        type seen = (type)(v * (3 + (i & 1))); \
        h = mix(h, (u64)__atomic_compare_exchange_n(&object, &seen, (type)(v + 9), 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)); h = mix(h, seen); \
        __atomic_store_n(&object, (type)(__atomic_load_n(&object, __ATOMIC_ACQUIRE) + 1), __ATOMIC_RELEASE); } while (0)
static void atomics(void) {
    u64 h = 0;
    shared8 = 0; shared16 = 0; shared32 = 0; shared64 = 0;                                               // the program may run more than once
    for (u32 i = 0; i < 100; ++i) {
        const u64 v = next();
        EVERY_OPERATION(shared8, u8); EVERY_OPERATION(shared16, u16); EVERY_OPERATION(shared32, u32); EVERY_OPERATION(shared64, u64);
        const u32 bit = i & 31;
        h = mix(h, __atomic_fetch_or(&shared32, 1u << bit, __ATOMIC_SEQ_CST) >> bit & 1);                 // lock bts and lock btr, if the compiler sees them
        h = mix(h, __atomic_fetch_and(&shared32, ~(1u << (bit ^ 5)), __ATOMIC_SEQ_CST) >> (bit ^ 5) & 1);
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
    }
    static u32 lock;
    static u64 guarded;
    guarded = 0;
    for (int i = 0; i < 1000; ++i) {
        while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) {}
        guarded += (u64)i;
        __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
    }
    put("atomics", mix(h, guarded));
}

// ---------------------------------------------------------------------------------------------------- large blocks
static u8 blocks[3][(1 << 20) + 64];
static void copies(void) {
    u8 *const from = blocks[0], *const to = blocks[1], *const other = blocks[2];
    for (u32 i = 0; i + 8 <= sizeof blocks[0]; i += 8) { const u64 v = next(); memcpy(from + i, &v, 8); }
    u64 h = 0;
    for (u32 n = 0; n < 300; ++n) {
        memset(to, (int)n, 340);
        memcpy(to + (n & 15), from + (n * 7 & 31), n);
        h = mix(h, compute_hash(to, 340));
    }
    put("small copies", h);
    memcpy(to + 3, from + 5, 1 << 20);
    memset(other + 1, 0xA5, 1 << 20);
    memcpy(other + 100, to, 700001);
    put("large copy", compute_hash(other, sizeof blocks[2]));
    memmove(to + 17, to + 3, 600000);                  // the source ends inside the destination, then the other way round
    memmove(to + 1000, to + 1033, 500000);
    memmove(to + 64, to + 65, 130);
    memmove(to + 65, to + 64, 130);
    put("moved", compute_hash(to, sizeof blocks[1]));
    put("compared", (u64)(memcmp(to, to, sizeof blocks[1]) == 0) + (u64)(memcmp(from, to, 5000) != 0) * 2);
}
API u64 compute_deep(u32 depth) {                      // a frame of several pages: Windows' compiler calls __chkstk for it
    volatile u8 room[9000];
    for (u32 i = 0; i < sizeof room; i += 500) room[i] = (u8)(i / 500 + depth);
    const u64 below = depth ? compute_deep(depth - 1) : 1;
    return below * 31 + room[depth * 500 % 9000] + room[8500];
}

EXPORT void compute_main(u64 seed) {
    compute_state = seed | 1;
    integers();
    loops();
    switches();
    structures();
    pointers();
    wide();
    text();
    atomics();
    copies();
    put("deep", compute_deep(9));
    compute_floats();
    compute_vectors();
    put("end", compute_state);
}
