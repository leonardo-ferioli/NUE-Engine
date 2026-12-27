#include "analyse/shapes.hpp"

namespace nue::legacy::ppc::tool::analysis {
namespace {
bool branches(const Insn& i) { return i.op == Op::b || i.op == Op::bc || i.op == Op::bclr || i.op == Op::bcctr; }
}  // namespace

bool ends(const Insn& i) {
    switch (i.op) {
        case Op::b: return !i.link();
        case Op::bc: case Op::bclr: case Op::bcctr: return !i.link() && (i.rd() & 0x14) == 0x14;
        case Op::rfi: case Op::rfid: return true;
        default: return false;
    }
}

bool makes_frame(const Insn& i) {
    if (i.rd() != 1 || i.ra() != 1) return false;
    return ((i.op == Op::stwu || i.op == Op::stdu) && i.simm() < 0) || i.op == Op::stwux || i.op == Op::stdux;
}

bool prologue(const Code& code, uint32_t address) {
    const Insn first = code.at(address);
    if (makes_frame(first)) return true;
    if (first.op != Op::mfspr || first.spr() != 8) return false;
    for (uint32_t at = address + 4; at <= address + 5 * 4; at += 4) {           // the compiler may have put other instructions between them
        const Insn i = code.at(at);
        if (makes_frame(i) || ((i.op == Op::stw || i.op == Op::std) && i.rd() == first.rd() && i.ra() == 1)) return true;
        if (i.op == Op::b && i.link()) return i.target() != at + 4;             // _savegpr0_14 and its like store LR themselves. bl .+4 only asks where it is
        if (i.op == Op::invalid || branches(i)) return false;
    }
    return false;
}

bool placed_like_a_start(const Code& code, uint32_t address) {
    const Code::Part* part = code.part(address);
    if (!part) return false;
    for (uint32_t before = address; before != part->begin;) {
        before -= 4;
        if (code.op(before) == Op::invalid || code.is(before, kTable)) return true;
        if (code.word(before) != kNop) return ends(code.at(before));
    }
    return true;
}

bool leaves_frame(const Code& code, uint32_t branch) {
    for (uint32_t at = branch - 4; at != branch - 9 * 4; at -= 4) {
        const Insn i = code.at(at);
        if (i.op == Op::invalid || branches(i) || makes_frame(i)) return false;
        if (i.op == Op::addi && i.rd() == 1) return i.ra() != 1 || i.simm() > 0;
        if ((i.op == Op::lwz || i.op == Op::ld) && i.rd() == 1) return true;    // the back chain
        if (i.op == Op::or_ && i.ra() == 1) return true;                        // mr r1, r11
    }
    return false;
}

}  // namespace nue::legacy::ppc::tool::analysis
