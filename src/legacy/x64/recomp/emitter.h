// How an instruction becomes C++ in nue_x64_recomp. The emitter is split by family of instructions: each family has one file here, emit_<family>.cpp, that
// registers a function per mnemonic (families.h), and one header of helpers that the code it writes calls (include/nue_legacy/x64/x64_<family>.h).
//
// A function per mnemonic receives an Emit: the instruction, and what is needed to write its operands as C++ without knowing where they live.
//
//   static bool emit_add(Emit& e) {                              // add r/m, r   and its other forms
//       const unsigned bits = e.bits(0);
//       e.line("{ const %s a = %s, b = %s;", e.type(bits), e.read(0).c_str(), e.read(1).c_str());
//       e.write(0, e.format("x64_add<%s>(c, a, b, 0x%x)", e.type(bits), e.live()));
//       e.line("}");
//       return true;                                             // false: a form this function does not know; the driver records a problem
//   }
//   void register_integer(Registry& r) { r.add(ZYDIS_MNEMONIC_ADD, &emit_add); ... }
//
// Rules of the generated text (the driver checks none of them, the tests do):
//   - the context is `c`; registers are c.r[n], c.v[n]; flags are c.cf and the others, 0 or 1;
//   - an instruction is self-contained: its temporaries are inside braces, so two instructions never clash;
//   - a flag is computed only if its bit is in e.live(); the others may be left as they were;
//   - memory is read and written only through e.read, e.write, e.address and the macros of x64_memory.h; an address inside the image is e.image(rva);
//   - control leaves an instruction only through the Emit functions for it (jump, call, ret, trap).
#pragma once
#include "../analyse/program.h"

#include <cstdarg>
#include <string>

namespace nue::x64recomp {

class Output;                                // recomp/output.h: the files being written

class Emit {
public:
    Emit(const Program& program, const Function& function, const Step& step, const Decoded& code, Output& out)
        : program(program), function(function), step(step), in(code), out_(out) {}

    const Program& program;
    const Function& function;
    const Step& step;
    const Decoded& in;                       // the instruction

    // ---- text                                                                                   recomp/emit_text.cpp
    void line(const char* format, ...);                          // one line of C++ inside the function
    std::string format(const char* format, ...) const;           // printf into a string
    static const char* type(unsigned bits, bool is_signed = false);   // "uint32_t", "int64_t"; 128 -> "V256"
    uint32_t live() const { return step.live_flags; }            // Flag bits this instruction must compute
    // The lock prefix, or xchg with memory: an atomic operation, which is the atomic family's. The others answer false.
    bool locked() const { return (in.info.attributes & ZYDIS_ATTRIB_HAS_LOCK) != 0 || (in.is(ZYDIS_MNEMONIC_XCHG) && (is_memory(0) || is_memory(1))); }

    // ---- operands                                                                               recomp/emit_operands.cpp
    unsigned count() const { return in.info.operand_count_visible; }
    const ZydisDecodedOperand& operand(unsigned i) const { return in.operands[i]; }
    unsigned bits(unsigned i) const { return in.operands[i].size; }
    bool is_register(unsigned i) const { return in.operands[i].type == ZYDIS_OPERAND_TYPE_REGISTER; }
    bool is_memory(unsigned i) const { return in.operands[i].type == ZYDIS_OPERAND_TYPE_MEMORY; }
    bool is_immediate(unsigned i) const { return in.operands[i].type == ZYDIS_OPERAND_TYPE_IMMEDIATE; }
    // The value of a general operand as an unsigned expression of its own width: a register view ("uint8_t(c.r[0] >> 8)" for ah), an immediate, or a load.
    // `as_bits` widens or narrows it: registers and memory with zeros, immediates as the instruction set does, with their sign.
    std::string read(unsigned i, unsigned as_bits = 0) const;
    std::string read_signed(unsigned i, unsigned as_bits = 0) const;     // the same, sign extended to as_bits
    // Stores an expression of the operand's width as the instruction set does: 32 bits clear the upper half of the register, 8 and 16 leave the rest.
    void write(unsigned i, const std::string& value);
    // The effective address of a memory operand as a uint64_t expression: base + index * scale + displacement, the fs or gs base added, 32-bit address size
    // wrapped, RIP-relative as an address inside the image. `lea` uses it with `segment` false.
    std::string address(unsigned i, bool segment = true) const;
    std::string image(uint64_t rva) const;                       // "(title_image + 0x1234)"
    // A general register by Zydis's name, read or written whole or in part: for implicit operands (rax and rdx of mul, rcx of rep, rsi and rdi).
    std::string reg(ZydisRegister r) const;
    void set_reg(ZydisRegister r, const std::string& value);
    // A vector operand as an lvalue of type V256. A register is "c.v[n]". A memory operand is loaded into a temporary declared by this call (`bytes` of it,
    // the rest zero) and, if `written`, stored back by vector_done(). Call it between the braces of the instruction. An operand that is only written: `loaded`
    // false, and the temporary starts as zero. MMX registers and the x87 stack are x64_x87.h's.
    std::string vector(unsigned i, unsigned bytes, bool written = false, bool loaded = true);
    void vector_done();
    // The number of a vector register (xmm3 and ymm3 are 3).
    unsigned vector_index(unsigned i) const { const ZydisRegister r = in.operands[i].reg.value; return r >= ZYDIS_REGISTER_YMM0 ? r - ZYDIS_REGISTER_YMM0 : r - ZYDIS_REGISTER_XMM0; }

    // ---- control                                                                                recomp/emit_control_flow.cpp
    std::string label(uint64_t rva) const;                       // "L_1090"
    void jump(uint64_t rva);                                     // goto inside the function, a tail call outside it
    void jump_if(const std::string& condition, uint64_t rva);
    void call(uint64_t rva);                                     // push the return address and call a function of the image
    void call_address(const std::string& target);                // push the return address and x64_call
    void tail_address(const std::string& target);                // x64_call and return: a jmp through an import or a pointer
    void ret(unsigned extra_bytes = 0);                          // in a function that moves the stack pointer: checks that it is still where it was at the entry
    void trap(const char* why);                                  // x64_trap with the instruction's address
    void problem(const char* format, ...);                       // cannot translate it faithfully: a line in the list of problems, and a trap in the code

private:
    Output& out_;
    struct Written { std::string name, address; unsigned bytes; };
    std::vector<Written> written_;
};

// The condition of a jcc, setcc or cmovcc over the flags of the context: "c.cf || c.zf". Null: not one of them.   recomp/conditions.cpp
const char* condition_of(ZydisMnemonic mnemonic);
// The flags it reads are what liveness sees through Decoded::flags_read.

using EmitFunction = bool (*)(Emit& e);

class Registry {
public:
    void add(ZydisMnemonic mnemonic, EmitFunction function);     // a second function for a mnemonic is tried when the first answers false
    bool emit(Emit& e) const;                                    // false: nobody knows this instruction
    size_t size() const;
};
Registry& registry();                                            // filled once, by register_all_families (families.h)

}  // namespace nue::x64recomp
