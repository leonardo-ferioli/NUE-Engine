// The text of one 64-bit function. Every group of instructions has a file and one function `bool emit_<group>(Writer&, const Insn&)` that appends the statements for an
// instruction of its group and says so, or answers false.
//
// In the text `c` is the context (nue_legacy/arm/a64/code.h). A statement never leaves a name behind: what needs one is a block of its own, so that a goto never crosses
// an initialization.
#pragma once
#include "a64/analyse/function.hpp"

namespace nue::legacy::arm::tool::a64 {

struct Writer {
    Unit& unit;
    const Image& image;
    const Analysis& analysis;
    const CodeFunction& function;
    std::string text;

    template <class... A> void line(fmt::format_string<A...> format, A&&... a) { text += "        "; text += fmt::format(format, std::forward<A>(a)...); text += '\n'; }

    // ---- registers as expressions. 31 is the zero register or the stack pointer: the instruction's form decides, so there are two of each
    std::string x(uint32_t n) const { return n == 31 ? "uint64_t(0)" : fmt::format("c.x[{}]", n); }
    std::string w(uint32_t n) const { return n == 31 ? "uint32_t(0)" : fmt::format("uint32_t(c.x[{}])", n); }
    std::string r(bool wide, uint32_t n) const { return wide ? x(n) : w(n); }
    std::string r_sp(bool wide, uint32_t n) const { return wide ? fmt::format("c.x[{}]", n) : fmt::format("uint32_t(c.x[{}])", n); }
    // Writes a register: a W form clears the upper half, register 31 as a destination is nothing (or sp in the forms that say so).
    void set(bool wide, uint32_t n, const std::string& value) { if (n == 31) line("(void)({});", value); else set_sp(wide, n, value); }
    void set_sp(bool wide, uint32_t n, const std::string& value) { line("c.x[{}] = {};", n, wide ? value : "uint32_t(" + value + ")"); }
    std::string shifted(bool wide, uint32_t n, uint32_t type, uint32_t amount) const;            // lsl, lsr, asr, ror of a register operand
    std::string extended(uint32_t n, uint32_t option, uint32_t shift) const;                    // uxtb to sxtx, as a 64-bit value
    std::string condition(uint32_t cond) const;
    std::string image_address(int64_t offset) const { return fmt::format("A64_IMAGE({}, 0x{:X}ull)", unit.program.name, uint64_t(offset)); }
    std::string label(uint32_t offset) const { return fmt::format("L_{:X}", offset); }
    void go_to(int64_t target);                                                                  // a goto inside the function, or a tail call
    void unimplemented(const Insn& i);
};

bool emit_integer(Writer& w, const Insn& i);            // integer.cpp: immediate and register data processing, crc32
bool emit_memory(Writer& w, const Insn& i);             // memory.cpp: loads and stores of general and vector registers, pairs, literals, prfm
bool emit_atomic(Writer& w, const Insn& i);             // atomic.cpp: exclusives, ordered accesses, the atomics of ARMv8.1
bool emit_flow(Writer& w, const Insn& i);               // flow.cpp: branches, calls, returns
bool emit_system(Writer& w, const Insn& i);             // system.cpp: svc, brk, hints, barriers, system registers, cache maintenance
bool emit_float(Writer& w, const Insn& i);              // float.cpp: scalar floating point
bool emit_simd(Writer& w, const Insn& i);               // simd.cpp and simd_*.cpp: Advanced SIMD, crypto, the structure loads and stores

void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function);

}  // namespace nue::legacy::arm::tool::a64
