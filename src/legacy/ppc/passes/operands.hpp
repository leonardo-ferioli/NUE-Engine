// What an instruction reads and writes, from the table of the instructions: for the pass that follows the registers a function gives back (kept.cpp). The passes over
// the text do not use this; a test compares the two.
#pragma once
#include "passes/registers.hpp"

namespace nue::legacy::ppc::tool::passes {

// Every general register counts here, r1, r2 and r13 too. LR, CTR and XER do not.
struct Touch {
    Regs read;
    Regs written;       // what may be another number afterwards
    Regs whole;         // of those, what keeps nothing of the old one
};
Touch touch(const Insn& i, const Profile& cpu);
Regs condition_fields(uint32_t mask);                                                     // the mask of mtcrf: the highest bit is CR0

// A load or store and the piece of memory it takes.
struct Memory {
    enum class What : uint8_t { Gpr, Fpr, Pair, Vector, Other } what = What::Other;     // a register as a whole; Pair: both halves as singles, by GQR0
    bool store = false, update = false, indexed = false;
    uint32_t bytes = 0;
    int32_t offset = 0;
};
bool memory(const Insn& i, const Profile& cpu, Memory& m);                               // false: neither, or one that takes several registers

}  // namespace nue::legacy::ppc::tool::passes
