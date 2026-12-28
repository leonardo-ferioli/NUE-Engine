// What a group of instructions works with while one of them runs. The groups are functions `bool group(Frame<Context>& f)`: they carry the instruction out and return true, or return false without having done anything when
// it is not one of theirs, like the groups of the recompiler (src/legacy/mips/emit/groups.hpp), whose files have the same subjects.
//
// A group leaves ctx.pc alone. step() (run.hpp) moves it to `next` afterwards, unless the host was asked something: then it is where the host left it.
#pragma once

#include "nue_legacy/mips/interp/interpreter.hpp"
#include "nue_legacy/mips/memory.hpp"
#include "nue_legacy/mips/rounding.hpp"
#include "word.hpp"

namespace nue::legacy::mips::interp {

template <class Context> inline constexpr bool mips1 = std::is_same_v<Context, R3000Context>;           // and with it: registers of 32 bits, a load delay, no likely branches, no traps
template <class Context> inline constexpr bool wide = sizeof(typename Context::Gpr) >= 8;

template <class Context> struct Frame {
    Context& ctx;
    uint8_t* base;
    Pending& pending;                    // for the next instruction
    const InterpreterOptions& options;
    const Word word;
    const uint32_t pc, next;             // its address, and where the program goes on after it: behind it, or in a delay slot where the jump goes
    const uint64_t a, b;                 // the registers rs and rt as this instruction sees them; on a processor with 32 bits the sign extension of what is there. $0 is 0 in every context
    bool before_branch = false;          // PSP: this is a comparison and the instruction after it the branch that looks at it
    bool behind_compare = false;         // PSP: and this is that branch
    bool asked = false;                  // the host had the program: ctx.pc is where it goes on
    bool skips = false;                  // a likely branch that is not taken: its slot costs its time and does not run

    uint32_t address() const { return uint32_t(a) + uint32_t(word.simm()); }
    void write32(unsigned n, uint32_t v) { if (n) set32(ctx.r[n], v); }
    void write64(unsigned n, uint64_t v) { if (n) set64(ctx.r[n], v); }
    // The result of a load, of mfc0, mfc2 and cfc2: on the R3000A the next instruction does not see it yet.
    void loaded32(unsigned n, uint32_t v) {
        if constexpr (mips1<Context>) {
            pending.late = n;
            pending.late_value = v;
        } else {
            write32(n, v);
        }
    }

    // Something that the bridge answers in the host's rounding mode, and that may send the program elsewhere (the words MIPS_SYSCALL, MIPS_TRAP, ... of recomp.h)
    template <class Call> void ask(Call&& call) {
        ctx.pc = next;
        leave_guest(ctx);
        call();
        enter_guest(ctx);
        asked = true;
    }
};

// ---- the groups that have no use for the kind of memory, compiled once for each processor
bool floating(Frame<Vr4300Context>& f);           // fpu_vr4300.cpp     coprocessor 1, without its loads and stores
bool floating(Frame<AllegrexContext>& f);         // fpu_allegrex.cpp
bool floating(Frame<R5900Context>& f);            // fpu_r5900.cpp
bool emotion(Frame<R5900Context>& f);             // r5900.cpp          the multiplier with three operands and the second pair of HI and LO, the shift amount register, plzcw
bool parallel(Frame<R5900Context>& f);            // mmi.cpp            operations on 128 bits
bool vector0(Frame<R5900Context>& f);             // vu0.cpp            vector unit 0 in macro mode, without its data memory
bool vector0_lanes(Frame<R5900Context>& f);       // vu0_vector.cpp     and of that, what calculates on four lanes
bool additions(Frame<AllegrexContext>& f);        // allegrex.cpp       ext, ins, seb, clz, min, rotr, madd, ...
bool vector(Frame<AllegrexContext>& f);           // vfpu.cpp           the vector unit, without its loads and stores
bool vector_lanes(Frame<AllegrexContext>& f);     // vfpu_vector.cpp    singles to quads
bool vector_matrix(Frame<AllegrexContext>& f);    // vfpu_matrix.cpp

}  // namespace nue::legacy::mips::interp
