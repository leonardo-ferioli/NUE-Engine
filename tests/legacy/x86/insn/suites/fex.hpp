// One program of FEX's 32-bit suite, as fex_make.cpp writes it and fex_run.cpp runs it.
#pragma once
#include "nue_legacy/x86/module.h"

#include <cstdint>

struct FexValue {
    char kind;                          // 'r' a general register by its number, 'x' an xmm register, 'm' an mm register or an x87 register by its physical number
    uint8_t n;
    uint64_t lo, hi;                    // 'm': significand, and sign and exponent
    bool whole;                         // both were given
};
struct FexMemory {                      // a region, or, with `given`, up to 8 bytes that stand there at the beginning
    uint32_t address, bytes;
    bool given;
    uint64_t value;
};
struct FexTest {
    int index;
    const char* name;
    const nue::legacy::x86::X86Module* module;
    const char* left_out;               // why it is not run, or null
    const FexValue* values;
    int value_count;
    const FexMemory* memory;            // regions first
    int memory_count;
};
extern const FexTest kFexTests[];
extern const int kFexTestCount;
