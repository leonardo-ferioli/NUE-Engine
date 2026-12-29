// What compute.c and compute_floats.c share. Functions marked API are called as the calling convention says; the compiler may call a `static` one otherwise.
#pragma once
#include "guest.h"

#define API NOINLINE

extern u64 compute_state;                              // of the generator; compute_main sets it, so nothing is known while the program is compiled
static inline u64 next(void) {
    compute_state ^= compute_state << 13;
    compute_state ^= compute_state >> 7;
    compute_state ^= compute_state << 17;
    return compute_state;
}
static inline u64 mix(u64 h, u64 v) { return (h ^ v) * 0x9E3779B97F4A7C15ull + (h >> 29); }
static inline u64 bits_of(double v) { u64 b; memcpy(&b, &v, 8); return b; }
static inline u64 bits_of_float(float v) { u32 b; memcpy(&b, &v, 4); return b; }

void compute_floats(void);
void compute_vectors(void);
u64 compute_hash(const void* data, usize bytes);
