// The writer of one function. Each group of instructions has a file with one function `bool emit_<group>(Emitter&)`: it looks at e.i, writes the statements and
// returns true, or returns false when the instruction is not of its group. translate.cpp asks them in turn.
//
//   case Op::add: e.line("{}.u64 = {}.u64 + {}.u64;", e.r(i.rd()), e.r(i.ra()), e.r(i.rb())); if (i.record()) e.record(i.rd()); return true;
//
// Statements use the names of include/nue_legacy/ppc/code.h and nothing else. A statement that needs a temporary opens a block of its own, because labels stand
// between instructions.
#pragma once
#include "recomp/unit.hpp"

#include <fmt/format.h>

namespace nue::legacy::ppc::tool {

class Emitter {
public:
    Emitter(Unit& u, const Function& f) : unit(u), fn(f), cpu(*u.cpu), options(u.options) {}

    Unit& unit;
    const Function& fn;
    const Profile& cpu;
    const Options& options;
    Insn i;                                     // the present instruction
    std::set<uint32_t> labels;                  // addresses in this function that something jumps to
    std::set<uint32_t> places;                  // flat functions: the ones LR and CTR may hold
    bool jumps = false, calls_inside = false;   // flat functions: a jump, or a call, through LR or CTR was written, and the end of the function answers it
    std::string text;

    template <class... A> void line(fmt::format_string<A...> format, A&&... args) {
        text += '\t';
        fmt::format_to(std::back_inserter(text), format, std::forward<A>(args)...);
        text += '\n';
    }
    // ---- registers, as the generated code names them
    std::string r(uint32_t n) const { return fmt::format("ctx.r{}", n); }
    std::string f(uint32_t n) const { return fmt::format("ctx.f{}", n); }                // .f64, .u64; on the 750 family also .ps1
    std::string v(uint32_t n) const { return fmt::format("ctx.v{}", n); }
    std::string cr(uint32_t n) const { return fmt::format("ctx.cr{}", n); }
    std::string cr_bit(uint32_t bit) const { static constexpr const char* kNames[] = {"lt", "gt", "eq", "so"}; return fmt::format("ctx.cr{}.{}", bit >> 2, kNames[bit & 3]); }
    std::string ctr() const { return "ctx.ctr"; }
    std::string xer() const { return "ctx.xer"; }
    // rA|0: "0" when the field is 0
    std::string r_or_zero(uint32_t n) const { return n == 0 ? std::string("0") : r(n) + ".u32"; }
    // The signed 16-bit immediate of the present instruction, as text: a number, or, where a relocation of a module that has no address yet fills it, an expression.
    // Every instruction with such a field takes it from here (addi, addis, ori, loads and stores with a displacement).
    std::string immediate() const {
        if (unit.linked.contains(i.address)) return fmt::format("int16_t(PPC_LOAD_U16({} + 2u))", place(i.address));        // the game's linker filled it in, in memory
        const auto t = unit.immediates.find(i.address);
        if (t == unit.immediates.end()) return fmt::format("{}", i.simm());
        const Target& a = *t->second;
        const std::string target = a.target_section == kPpcAbsolute ? fmt::format("0x{:X}u", a.target) : fmt::format("({}_bases[{}] + 0x{:X}u)", unit.program.name, a.target_section, a.target);
        return fmt::format("int16_t({})", a.type == 6 ? fmt::format("({} + 0x8000u) >> 16", target) : a.type == 5 ? target + " >> 16" : target);      // R_PPC_ADDR16_HA, _HI, _LO
    }
    // An address of this program, for code: LR after a call, what a stop or a trap names. A number, or an expression where the program has no address yet.
    std::string place(uint32_t address) const { return unit.place(address); }
    // For a switch over an address the guest made: the expression to switch over, and the constant that stands for an address of this function's section.
    std::string switched(const std::string& address) const {
        return unit.program.relocatable ? fmt::format("{} - {}_bases[{}]", address, unit.program.name, unit.section_of(fn.address)) : address;
    }
    uint32_t constant(uint32_t address) const { return unit.program.relocatable ? address - section_place(unit.section_of(fn.address)) : address; }
    // The effective address, 32 bits: of a displacement form, and of an indexed form.
    std::string address() const {
        const std::string offset = immediate();
        if (i.ra() == 0) return fmt::format("uint32_t({})", offset);
        return offset == "0" ? r(i.ra()) + ".u32" : fmt::format("{}.u32 + {}", r(i.ra()), offset);
    }
    std::string address(int32_t offset) const {             // of the forms with another displacement: ds of ld and std, 12 bits of psq_l
        if (i.ra() == 0) return fmt::format("0x{:X}u", uint32_t(offset));
        return offset == 0 ? r(i.ra()) + ".u32" : fmt::format("{}.u32 + {}", r(i.ra()), offset);
    }
    std::string indexed() const { return i.ra() == 0 ? r(i.rb()) + ".u32" : fmt::format("{}.u32 + {}.u32", r(i.ra()), r(i.rb())); }

    // ---- what depends on the mode of the processor
    const char* full() const { return cpu.mode64 ? "s64" : "s32"; }                      // the part of a register that record forms and carries look at
    const char* full_unsigned() const { return cpu.mode64 ? "u64" : "u32"; }
    void record(uint32_t n) { line("ctx.cr0.compare<{}>({}.{}, 0, {});", cpu.mode64 ? "int64_t" : "int32_t", r(n), full(), xer()); }     // Rc = 1

    // ---- what cannot be said faithfully
    template <class... A> void problem(fmt::format_string<A...> format, A&&... args) { unit.problem(fmt::format("{:08X}: {}", i.address, fmt::format(format, std::forward<A>(args)...))); }
    void stop(const char* why, uint32_t address, const std::string& what) { line("PPC_STOP({}, {}, \"{}\");", why, place(address), what); }
};

bool emit_branch(Emitter& e);           // branch.cpp        b, bc, bclr, bcctr and their calls, jump tables
bool emit_integer(Emitter& e);          // integer.cpp       add, subtract, multiply, divide, logical, extend, count
bool emit_compare(Emitter& e);          // compare.cpp       cmp and its forms, instructions on condition register bits, mfcr, mtcrf, mcrxr
bool emit_rotate(Emitter& e);           // rotate.cpp        rlwinm, rldicl, slw, srawi and their families
bool emit_load_store(Emitter& e);       // load_store.cpp    integer and floating-point loads and stores, multiple, string, byte-reversed, reservations, dcbz
bool emit_system(Emitter& e);           // system.cpp        special registers, MSR, sc, rfi, traps, barriers, cache hints
bool emit_float(Emitter& e);            // float.cpp         scalar floating point, FPSCR
bool emit_paired(Emitter& e);           // paired.cpp        ps_*
bool emit_quantized(Emitter& e);        // quantized.cpp     psq_*
bool emit_vector_integer(Emitter& e);   // vector_integer.cpp
bool emit_vector_float(Emitter& e);     // vector_float.cpp
bool emit_vector_permute(Emitter& e);   // vector_permute.cpp    merge, pack, unpack, permute, splat, shift, select
bool emit_vector_memory(Emitter& e);    // vector_memory.cpp     lvx, stvx, lvlx, lvsl ...

// ---- branch.cpp, for the end of a function: the code goes on at an address that is not the next statement
void go_to(Emitter& e, uint32_t to);
void leave(Emitter& e);                 // `return;`, with what a function that saved a context owes
std::string tail_call(Emitter& e, const std::string& address);     // to an address known at run time

// ---- flat.cpp: functions whose LR and CTR may lead to any place in them
std::set<uint32_t> flat_places(const Unit& unit, const Function& function);
void flat_begin(Emitter& e);            // the first lines: where the function was entered
void flat_jump(Emitter& e, const std::string& to, bool through_ctr);    // blr, bctr
void flat_call(Emitter& e, const std::string& to);                      // blrl, bctrl; LR is written already
void flat_end(Emitter& e);              // the switch all jumps share

// The C++ of one function, `PPC_FUNC(name) { ... }`.
std::string translate(Unit& unit, const Function& function);

}  // namespace nue::legacy::ppc::tool
