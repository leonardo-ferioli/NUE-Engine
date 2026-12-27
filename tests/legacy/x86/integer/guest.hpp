// The parts of the guest. Each guest_<case>.hpp adds the functions that run_<case>.cpp calls; run_<case>.cpp says what they return.
#pragma once
#include "legacy/x86/asm.hpp"

#include <string>
#include <vector>

namespace integer_test {
using namespace x86_test;

inline const Operand ch = reg(ZYDIS_REGISTER_CH), dh = reg(ZYDIS_REGISTER_DH), bh = reg(ZYDIS_REGISTER_BH), cx = reg(ZYDIS_REGISTER_CX), dx = reg(ZYDIS_REGISTER_DX), bx = reg(ZYDIS_REGISTER_BX);

// The assembler with a list of the functions: `main` calls each one, so that the analysis finds it.
struct Guest : Asm {
    std::vector<std::string> functions;
    using Asm::Asm;
    void function(const std::string& name) { align(16); label(name); functions.push_back(name); }

    // The instructions that need no thought, by name. The rest goes in with raw().
    void mov(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_MOV, {a, b}); }
    void add(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_ADD, {a, b}); }
    void adc(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_ADC, {a, b}); }
    void sub(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_SUB, {a, b}); }
    void sbb(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_SBB, {a, b}); }
    void cmp(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_CMP, {a, b}); }
    void test(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_TEST, {a, b}); }
    void lea(const Operand& a, const Operand& b) { op(ZYDIS_MNEMONIC_LEA, {a, b}); }
    void pop(const Operand& a) { op(ZYDIS_MNEMONIC_POP, {a}); }
    void argument(const Operand& r, int n) { mov(r, mem(esp, 4 + 4 * n)); }                    // before anything is pushed
    void zero(const Operand& r) { op(ZYDIS_MNEMONIC_XOR, {r, r}); }
    void set(int condition, int byte_register) { raw({0x0F, 0x90 | condition, 0xC0 | byte_register}); }      // setcc al (0), cl, dl, bl, ah, ch, dh, bh (7)
};

inline constexpr uint32_t kData = 0x20000;                                                      // 4 KiB, written by the guest and by the test
}  // namespace integer_test
