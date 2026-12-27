// The writer of one function. Each family of instructions has a file with one function `bool emit_<family>(Emitter&)`: it looks at e.i, writes the statements and
// returns true, or returns false when the instruction is not of its family. translate.cpp asks them in turn.
//
//   case ZYDIS_MNEMONIC_ADD:
//       e.modify(i.op[0], [&](const std::string& old) { return e.call("x86_add", i.op[0].size, {old, e.value(i.op[1])}); });
//       return true;                                   // { ctx.eax.u32 = x86_add<0x8D5u, uint32_t>(f, ctx.eax.u32, ctx.ecx.u32); }
//
// Statements use the names of include/nue_legacy/x86/code.h and nothing else. The flags are the local `f`. Each instruction stands in a block of its own, because
// labels stand between instructions.
#pragma once
#include "analyse/passes.hpp"

#include <fmt/format.h>

#include <functional>
#include <initializer_list>

namespace nue::legacy::x86::tool {

class Emitter {
public:
    Emitter(Unit& u, const Function& function) : unit(u), fn(function), use(find_flag_use(u, function)) {}

    Unit& unit;
    const Function& fn;
    FlagUse use;
    Insn i;                                                 // the present instruction
    std::string text;

    template <class... A> void line(fmt::format_string<A...> format, A&&... args) {
        text += "    ";
        fmt::format_to(std::back_inserter(text), format, std::forward<A>(args)...);
        text += '\n';
    }

    // ---- operands. A value has the operand's unsigned type: uint8_t, uint16_t, uint32_t (uint64_t in memory)
    static const char* type(unsigned bits);                 // "uint32_t"
    static const char* signed_type(unsigned bits);          // "int32_t"
    std::string reg(ZydisRegister r) const;                 // an lvalue: ctx.eax.u32, ctx.ecx.u16, ctx.edx.l, ctx.ebx.h
    std::string address(const ZydisDecodedOperand& o) const;            // the effective address with its segment, a uint32_t
    std::string bit_address(const ZydisDecodedOperand& o, const std::string& index) const;             // of the word that has bit `index` of the string of bits at o
    std::string load(const char* type, const ZydisDecodedOperand& o, const std::string& at) const;      // a read of memory at the expression `at`; o says what kind of access it is
    std::string value(const ZydisDecodedOperand& o) const;  // a register, an immediate (extended to the size of the first operand), or memory
    std::string value_as(const char* type, const ZydisDecodedOperand& o) const;                         // memory only: float, double, X86Xmm
    void store(const char* type, const ZydisDecodedOperand& o, const std::string& at, const std::string& value);
    void assign(const ZydisDecodedOperand& o, const std::string& value);                                 // to a register or memory
    void modify(const ZydisDecodedOperand& o, const std::function<std::string(const std::string& old)>& change);     // reads and writes it, with its address computed once

    // ---- flags
    uint32_t needed() const { return use.at(i.address); }   // those that something may read after this instruction
    std::string call(const char* helper, unsigned bits, std::initializer_list<std::string> arguments) const;     // helper<needed, type>(f, arguments...)
    static const char* condition(unsigned code);            // of jcc, setcc, cmovcc: X86_CC_NZ
    void save_flags();                                      // before anything that may read them in ctx.eflags
    void load_flags();                                      // after anything that may have changed them there

    // ---- control
    bool inside(uint32_t target) const;                     // of this function
    std::string go(uint32_t target) const;                  // a statement: goto, tail call, or a call through the table and return
    void call_address(uint32_t target);                     // a direct call; the return address is pushed

    // ---- what cannot be said faithfully
    template <class... A> void problem(fmt::format_string<A...> format, A&&... args) {
        unit.problem(fmt::format("{:08X}: {}", i.address, fmt::format(format, std::forward<A>(args)...)));
    }

private:
    std::string offset(const ZydisDecodedOperand& o) const;             // the address inside its segment
    enum class Access { Ram, Any, Hardware };
    Access access(const ZydisDecodedOperand& o) const;
};

// In this order: a file may leave a form of its instructions to a later one.
bool emit_atomic(Emitter& e);           // lock prefix, xchg with memory, cmpxchg, cmpxchg8b, xadd
bool emit_move(Emitter& e);             // mov movzx movsx lea xchg cbw cwde cwd cdq bswap xlat lds les lfs lgs lss nop
bool emit_arith(Emitter& e);            // add adc sub sbb cmp inc dec neg
bool emit_logic(Emitter& e);            // and or xor not test
bool emit_control(Emitter& e);          // call jmp jcc ret loop loope loopne jecxz jcxz setcc cmovcc
bool emit_stack(Emitter& e);            // push pop pushad popad pushfd popfd enter leave
bool emit_shift(Emitter& e);            // shl shr sar rol ror rcl rcr shld shrd
bool emit_bits(Emitter& e);             // bt bts btr btc bsf bsr, decimal adjust
bool emit_muldiv(Emitter& e);           // mul imul div idiv
bool emit_string(Emitter& e);           // movs stos cmps scas lods ins outs, rep
bool emit_flags(Emitter& e);            // lahf sahf salc clc stc cmc cld std cli sti
bool emit_system(Emitter& e);           // cpuid rdtsc in out int int3 into bound hlt ud2, privileged instructions, prefetch, sfence.
                                        // Names what is newer than the processor: whoever translates such an instruction stands before it
bool emit_x87_move(Emitter& e);         // fld fst fild fist constants fxch fcmov
bool emit_x87_arith(Emitter& e);        // fadd ... fsqrt fabs fchs frndint fprem fscale
bool emit_x87_compare(Emitter& e);      // fcom fucom fcomi ftst fxam
bool emit_x87_control(Emitter& e);      // fldcw fnstsw fninit fnsave ffree fxsave ldmxcsr emms
bool emit_x87_function(Emitter& e);     // fsin fcos fptan fpatan f2xm1 fyl2x
bool emit_mmx(Emitter& e);
bool emit_sse_move(Emitter& e);         // movaps movss shufps unpck movmskps
bool emit_sse_arith(Emitter& e);        // add sub mul div sqrt rcp rsqrt min max, logic
bool emit_sse_compare(Emitter& e);      // cmpps comiss ucomiss
bool emit_sse_convert(Emitter& e);      // cvt*

// The C++ of one function, `X86_FUNC(name) { ... }`.
std::string translate(Unit& unit, const Function& function);

}  // namespace nue::legacy::x86::tool
