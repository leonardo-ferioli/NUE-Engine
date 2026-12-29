// One pair of a program that has left its translation: the two halves on the values that are on their way (code.hpp). What emit/ writes as text, done at once.
#pragma once

#include "nue_legacy/ps2/vu_recomp/code.hpp"

namespace nue::legacy::ps2::vu_recomp {

struct Leaving {
    VuRegisters r;
    Flight f;
    DataMemory memory;
    unsigned unit;
    uint32_t top, itop, code_mask;
    uint32_t at = 0, after = 0, target = 0;                      // this pair, the next one, and the one after that, which a branch sets
    Pipeline state = {};                                         // as this pair begins

    void arrive(const Arrivals& arrivals);
};

void upper_half(Leaving& p, const Instruction& i);
void lower_half(Leaving& p, const Instruction& i);

// A new version of a list: the others move up. Which of them still count is the pipeline's business.
template <class T, size_t N> inline void push(T (&list)[N], const T& v) {
    for (size_t n = N; --n > 0;) list[n] = list[n - 1];
    list[0] = v;
}

}  // namespace nue::legacy::ps2::vu_recomp
