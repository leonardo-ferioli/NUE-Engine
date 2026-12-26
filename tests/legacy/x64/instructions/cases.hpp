// The list of instruction forms of a family (cases_<family>.cpp), as make_cases.cpp takes it.
//
//   void add_cases(Cases& c) {
//       for (const unsigned bits : {8u, 16u, 32u, 64u}) {
//           c.add(ZYDIS_MNEMONIC_ADD, {gpr(bits, 0), gpr(bits, 1)});
//           c.add(ZYDIS_MNEMONIC_ADD, {gpr(bits, 0), data(bits / 8)});
//       }
//   }
//
// What run_cases.cpp gives every case: random registers (many of them 0, 1, -1 and the largest and smallest numbers of each width), random vectors, flags, and 4 KiB of
// random memory. rbx, rsi and rdi point into that memory and r12 is a small index, so a memory operand is data(...) or one over those registers; rsp points into a stack.
// String instructions get a small rcx, both directions, and sometimes a destination that overlaps the source.
// Do not write rbx, rsp, rsi, rdi or r12 before using them as an address in the same case; jumps, calls and rip-relative operands belong in pipeline/.
#pragma once
#include "support/assembler.hpp"

#include <string>
#include <vector>

namespace nue::x64test {

inline Operand data(unsigned bytes, int64_t displacement = 0x40) { return mem(bytes, ZYDIS_REGISTER_RBX, displacement); }
inline Operand data_indexed(unsigned bytes, unsigned scale) { return mem(bytes, ZYDIS_REGISTER_RBX, 0x10, ZYDIS_REGISTER_R12, scale); }

struct CaseOptions {
    ZydisInstructionAttributes prefixes = 0;
    uint32_t ignored_flags = ~0u;      // bits of RFLAGS that are not compared. Default: what the manual leaves undefined for this instruction
    bool estimate = false;             // the result is an approximation that differs between processors: compared to 12 bits
    // 4 or 8: arithmetic on floats or doubles. An element where both sides have a NaN counts as equal: which of two NaNs comes out depends on the order in which a compiler
    // writes a sum, and ARM's own NaN has the other sign. Leave it 0 where the bits are the instruction's meaning: moves, logic, shuffles, min, max, compares.
    unsigned float_bytes = 0;
};
struct Case { std::vector<uint8_t> code; CaseOptions options; };

class Cases {
public:
    void add(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands, CaseOptions options = {}) {
        Assembler a;
        if (!a.encode(mnemonic, operands, options.prefixes)) { ++refused; std::printf("no such form: %s with %zu operands\n", ZydisMnemonicGetString(mnemonic), operands.size()); return; }
        all.push_back({a.bytes, options});
    }
    void bytes(std::initializer_list<uint8_t> code, CaseOptions options = {}) { all.push_back({code, options}); }      // encodings an assembler does not choose
    std::vector<Case> all;
    unsigned refused = 0;              // a form that does not exist is a mistake of the list: make_cases fails
};

void add_cases(Cases& cases);

}  // namespace nue::x64test
