// The two halves of the family "avx": emit_avx.cpp (lane instructions, and what moves whole halves) and emit_avx_moves.cpp (the rest).
#pragma once
#include "families.h"
#include "lane_ops.h"

#include <string>

namespace nue::x64recomp {

// The console's processor has AVX and F16C. A mnemonic of theirs can have forms that came later: vpaddd of 256 bits and vbroadcastss from a register are AVX2.
inline bool is_console_avx(const Emit& e) { return e.in.info.meta.isa_set == ZYDIS_ISA_SET_AVX || e.in.info.meta.isa_set == ZYDIS_ISA_SET_F16C; }
// Wraps a function of this family when it is registered, so that none of them can translate another set's form by mistake.
template <EmitFunction f> bool console_avx(Emit& e) { return is_console_avx(e) && f(e); }

// Whether a form works on 256 bits is asked of its registers: the bit L of the prefix, and with it info.avx.vector_length, means nothing in a scalar one.
inline bool is_xmm(const Emit& e, unsigned i) { return e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == ZYDIS_REGCLASS_XMM; }
inline bool is_ymm(const Emit& e, unsigned i) { return e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == ZYDIS_REGCLASS_YMM; }
// The immediate, which is always the last operand.
inline unsigned immediate_of(const Emit& e) { return unsigned(e.operand(e.count() - 1).imm.value.u & 0xFF); }

// Writes `operand 0 = low(a, source)` for a form of 128 bits, and the same with `high` on the upper halves for one of 256 (x64_avx.h: x64_vex128, x64_vex256
// and their kin). The functions are named with their template arguments. Sources::One: operand 1 is the source; Two: operand 1 is a, operand 2 the source.
// `memory_bytes`: how much of a source in memory the form of 128 bits reads; that of 256 reads 32. `high` may be empty when there is no form of 256.
enum class Sources : unsigned char { One, Two };
void write_vex(Emit& e, Sources sources, const std::string& low, const std::string& high, unsigned memory_bytes = 16);      // emit_avx.cpp

void register_avx_moves(Registry& r);        // emit_avx_moves.cpp

}  // namespace nue::x64recomp
