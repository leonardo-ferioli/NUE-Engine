// A recorded test of SingleStepTests/80386 as moo_make.cpp hands it to moo_run.cpp, in <folder>/moo.tests: Head, then for each test Test and its words of memory.
#pragma once
#include <cstdint>

namespace moo {

struct Head { uint32_t tests, zero; };
struct Test {
    uint32_t address;                   // of its function
    uint32_t segment;                   // where the one segment it uses begins
    uint32_t fs, gs;                    // the same for these two, whose base the recompiled code adds itself
    uint32_t in[8], flags_in;           // eax ecx edx ebx esp ebp esi edi
    uint32_t out[8], flags_out;
    uint32_t masks[8], flags_mask;      // the bits that the 386 and this processor's manual define
    uint32_t before, after;             // how many bytes of memory: each a word, address | value << 24
    char file[16];
    uint32_t index;
    char text[60];
};

}  // namespace moo
