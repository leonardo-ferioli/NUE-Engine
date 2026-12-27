// Pieces of code as compilers write them, for the programs and the guest of the analysis tests.
#pragma once
#include "legacy/x86/asm.hpp"

namespace analysis_test {
using namespace x86_test;

using Names = std::initializer_list<const char*>;
enum : int { kEax, kEcx, kEdx };
enum : int { kBelow = 2, kNotBelow = 3, kZero = 4, kNotZero = 5, kBelowOrEqual = 6, kAbove = 7 };             // conditions of jcc

inline void mov(Asm& a, const Operand& to, const Operand& from) { a.op(ZYDIS_MNEMONIC_MOV, {to, from}); }
inline void compare(Asm& a, int r, int n) { a.raw({0x83, 0xF8 | r, n}); }                                    // cmp r, n
inline void jump_table(Asm& a, int r, const std::string& table) { a.raw({0xFF, 0x24, 0x85 | r << 3}); a.address(table); }        // jmp [r * 4 + table]
inline void block(Asm& a, const std::string& name, uint32_t n) { a.label(name); mov(a, eax, imm(n)); a.ret(); }                  // six bytes that return n
inline void main_of(Asm& a, Names functions) {
    a.label("main");
    for (const char* f : functions) a.call(f);
    a.ret();
    a.align(16);
}
inline void words(Asm& a, const std::string& name, Names targets) {
    a.label(name);
    for (const char* t : targets) a.address(t);
    a.label(name + ".end");
}

}  // namespace analysis_test
