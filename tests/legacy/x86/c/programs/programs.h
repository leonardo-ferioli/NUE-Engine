// C programs that are compiled twice from the same source: for i686 Windows with the instructions of a Pentium III, to be recompiled, and for the host, to say what
// they have to print. They write text through these functions; a number with a fraction goes out as its bits, so that one bit that differs is seen.
#pragma once

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;
typedef long long i64;
_Static_assert(sizeof(u32) == 4 && sizeof(u64) == 8, "the types of both compilers");

void put_char(char c);
void put_text(const char* s);
void put_hex(u32 v);
void put_long(u64 v);                   // 16 digits
void put_number(i32 v);                 // decimal
void put_double(double v);              // its bits
void put_float(float v);
void put_line(const char* name, u32 v); // "name 0123ABCD"

typedef void Program(void);
Program checksums, sorting, wide_numbers, matrices, strings, function_pointers, switches, conversions, exceptions;

int run_program(int which, char* out, int size);        // how many characters it wrote. output.c

// Numbers that are the same everywhere and that no compiler knows in advance.
typedef struct { u32 state; } Random;
static inline u32 next_random(Random* r) {
    u32 v = r->state;
    v ^= v << 13;
    v ^= v >> 17;
    v ^= v << 5;
    return r->state = v;
}

#define COUNT(a) ((i32)(sizeof(a) / sizeof((a)[0])))
#define APART __attribute__((noinline))
