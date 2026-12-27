// What the files of MMX and SSE instructions share: the registers as text, and the source of an instruction as the helpers of mmx.h and sse.h want it.
//
// emit_system stands before these files and names what belongs to SSE2: many mnemonics (paddb, movq, cvtps2pi's neighbours) exist for mm and for xmm registers.
#pragma once
#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

inline bool is_simd(const Insn& i) { return i.d.meta.isa_set == ZYDIS_ISA_SET_PENTIUMMMX || i.d.meta.isa_set == ZYDIS_ISA_SET_SSE; }

inline std::string mm(const ZydisDecodedOperand& o) { return fmt::format("ctx.st[{}].mm", unsigned(o.reg.value - ZYDIS_REGISTER_MM0)); }
inline std::string xmm(const ZydisDecodedOperand& o) { return fmt::format("ctx.xmm[{}]", unsigned(o.reg.value - ZYDIS_REGISTER_XMM0)); }

// mm or memory of the size that the instruction reads: punpckl* reads 32 bits, and the upper half does not matter to it.
inline std::string mm_source(const Emitter& e, const ZydisDecodedOperand& o) { return is_register(o) ? mm(o) : e.value(o); }
// xmm or memory: all four lanes, lane 0, or the lower two as 64 bits.
inline std::string xmm_source(const Emitter& e, const ZydisDecodedOperand& o) { return is_register(o) ? xmm(o) : e.value_as("X86Xmm", o); }
inline std::string float_source(const Emitter& e, const ZydisDecodedOperand& o) { return is_register(o) ? xmm(o) + ".f[0]" : e.value_as("float", o); }
inline std::string pair_source(const Emitter& e, const ZydisDecodedOperand& o) { return is_register(o) ? xmm(o) + ".q[0]" : e.value_as("uint64_t", o); }

inline unsigned immediate(const ZydisDecodedOperand& o) { return unsigned(o.imm.value.u) & 0xFF; }

// Behind every instruction that touches an mm register: the x87 unit is in MMX state.
inline void uses_mmx(Emitter& e) { e.line("mmx_use(ctx);"); }

}  // namespace nue::legacy::x86::tool
