// What tells the first instruction of a function from data that decodes as one. Asked only about guesses: proven code may begin as it likes.
//
// After ds-decomp's lib/src/analysis/{function_start,illegal_code}.rs (MIT, Copyright (c) 2025 Aetias, commit 3b2df91; licenses/ds-decomp-MIT.txt), whose rules come from
// Metrowerks code of Nintendo DS programs. Translated to the record of this decoder.
#include "a32/analyse/find.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {
bool argument(int n) { return n <= 3 || n == 13 || n == 15; }           // -1: there is none
}  // namespace

bool can_start(const Instr& i) {
    if (i.op == Op::Undefined || i.cond != kAlways) return false;       // no function opens with a condition
    if (!i.thumb) return i.op != Op::Eor || i.rm < 0 || (i.rd != i.rn && i.rd != i.rm && i.rn != i.rm);
    if (i.data()) {
        if (!argument(i.rn)) return false;                              // only r0 to r3, sp and pc hold anything at the start
        if (i.op == Op::Mov && i.rm >= 0 && i.rs < 0) {
            if (i.shift == Shift::None && i.rd == i.rm) return false;   // does nothing: filler, or a halfword of zeros
            if (i.shift == Shift::Lsr && i.amount % 4 == 0 && i.amount != 16 && i.amount != 24) return false;       // bytes from 0 to 7 read as code look like that
        }
        return true;
    }
    if (i.loads() || i.stores()) {
        if (!argument(i.rn)) return false;
        if ((i.op == Op::Strh || i.op == Op::Strb) && i.rd == i.rn) return false;                                   // *p = p, cut to a byte
        if ((i.op == Op::Ldr || i.op == Op::Ldrb) && i.rm > 3) return false;
    }
    return true;
}

bool odd_code(const Instr& i) {
    if (i.thumb && i.raw == 0) return true;                             // a halfword of zeros
    return i.stores() && i.rm >= 0 && i.rm == i.rn;                     // [r3, r3]
}

}  // namespace nue::legacy::arm::tool::a32
