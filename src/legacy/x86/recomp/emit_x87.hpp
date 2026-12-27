// What the five files of x87 instructions share. Zydis names the operation that is done, not the digit of the opcode: DC E0+i is FSUBR and DC E8+i is FSUB, with the
// destination as the first operand. An instruction with a memory operand has that one alone; st0 is then not among the visible operands.
#pragma once
#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

inline unsigned st(const ZydisDecodedOperand& o) { return unsigned(o.reg.value - ZYDIS_REGISTER_ST0); }

// A memory operand as a double. Integers are those of the FI instructions.
inline std::string x87_real(const Emitter& e, const ZydisDecodedOperand& o) {
    return o.size == 32 ? fmt::format("x87_f32({})", e.value_as("float", o)) : e.value_as("double", o);
}
inline std::string x87_integer(const Emitter& e, const ZydisDecodedOperand& o) {
    return fmt::format("double({}({}))", Emitter::signed_type(o.size), e.value(o));
}

}  // namespace nue::legacy::x86::tool
