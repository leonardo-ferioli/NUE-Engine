// An interpreter of guest code: the instructions of the family's processors one after the other, on the contexts, the memory and the operations (ops/*.hpp) that recompiled code works with.
//
//   Interpreter<AllegrexContext, psp::Memory> interpreter(&table);
//   interpreter.run(ctx, base, until);                              what Host::run does, for a program of which some code, or all of it, has no translation
//
//   void missing(Context& ctx, uint8_t* base) override {            a bridge whose project allows it to run code that nobody saw at build time
//       if (table.enter(ctx, base) || interpreter.fallback(ctx, base)) return;
//       Host::missing(ctx, base);
//   }
//
// Interpreted and translated code mix: where the function table has a function, that one runs, and the interpreter goes on wherever it left ctx.pc. An interpreted call does not use the host's stack.
//
// What the instructions mean is in ops/*.hpp, for both; the interpreter has a decoder of its own (src/legacy/mips/interp), so a library that uses it brings nothing of the recompiler.
//
// ctx.pc means what context.hpp says whenever control is outside: at a host function, at a checkpoint, at a system call, and when run and fallback come back. Between the instructions it is the address of the next
// one. All of it runs in the guest's rounding mode, like translated code (rounding.hpp): whoever calls run() or step() by hand puts enter_guest(ctx) before and leave_guest(ctx) after it.
//
// The object holds nothing of a thread: one serves all threads of a machine, also when a host function changes threads in the middle of an interpreted one.
#pragma once

#include "nue_legacy/mips/function_table.hpp"

#include <type_traits>
#include <vector>

namespace nue::legacy::mips {

namespace interp {

// What an instruction leaves for the next one.
struct Pending {
    bool slot = false;                   // the next instruction sits in the delay slot of a jump
    bool taken = false;                  // and after it the program goes on at `target`, otherwise behind it
    uint32_t target = 0;
    unsigned late = 0;                   // R3000A: the register that a load writes once the next instruction is over; 0: none
    uint32_t late_value = 0;
    bool compared = false;               // PSP: the next instruction is a branch right behind the comparison that it looks at, which it sees too late (ops/fpu.hpp)
};

// The PlayStation's geometry engine: the functions of nue_legacy/ps1/gte/gte.hpp, which has exactly these.
struct GeometryEngine {
    uint32_t (*read_data)(const uint32_t* data, unsigned reg);
    void (*write_data)(uint32_t* data, unsigned reg, uint32_t value);
    uint32_t (*read_control)(const uint32_t* control, unsigned reg);
    void (*write_control)(uint32_t* control, unsigned reg, uint32_t value);
    void (*command)(uint32_t* data, uint32_t* control, uint32_t word);
};

struct CodeRange { uint32_t begin = 0, end = 0; };       // offsets from `base`, as Memory::fold gives them

}  // namespace interp

struct InterpreterOptions {
    Profile profile = Profile::none;                     // none: the processor that has this context. The I/O processor of the PlayStation 2 shares the R3000A's: say Profile::iop for it
    const interp::GeometryEngine* geometry = nullptr;    // null: its registers are plain words and its commands go to Host::cop2, as in recomp.h
    bool checkpoints = true;                             // charges guest time and asks Host::checkpoint, in contexts that have a slice
    std::vector<interp::CodeRange> code;                 // where code may be. Empty: anywhere but in the last 256 bytes of the address space, where call_guest has its return address
};

template <class Context, class Memory> class Interpreter {
public:
    using Pending = interp::Pending;

    explicit Interpreter(const FunctionTable<Context>* table = nullptr, InterpreterOptions options = {});

    // Runs from ctx.pc until the program comes to `until`. Functions of the table run as they are, and code that can be entered in the middle is entered there. Where no code may be, Host::missing is asked.
    void run(Context& ctx, uint8_t* base, uint32_t until) const;

    // For Host::missing, after FunctionTable::enter did not find anything: interprets the code at ctx.pc until it goes back to the address that is in ra now. A program that leaves for somewhere else (longjmp, a
    // coroutine) is followed there, unless whoever called looks where ctx.pc is when a call comes back, as the host and code made with checked returns do: then it is theirs as soon as it gets to translated code,
    // and the callers look for the address among their labels (context.hpp). False: no code may be at ctx.pc, and nothing ran.
    bool fallback(Context& ctx, uint8_t* base) const;

    // One instruction, the one at ctx.pc, whatever the table says about the place. `pending` is what the instruction before left behind, and becomes what this one leaves.
    void step(Context& ctx, uint8_t* base, Pending& pending) const;

    // The value of a load that is on its way gets there. For whoever stops between two instructions: run and fallback do it before they go anywhere else.
    static void settle([[maybe_unused]] Context& ctx, [[maybe_unused]] Pending& pending) {
        if constexpr (std::is_same_v<Context, R3000Context>) {
            if (pending.late) ctx.r[pending.late].u32 = pending.late_value;
            pending.late = 0;
        }
    }

    const InterpreterOptions& options() const { return options_; }

private:
    // Addresses between two sections that can be entered in the middle, by the bits of code_mask
    struct Gap {
        uint64_t begin = 0, end = 0;
        bool has(uint32_t address) const { return address >= begin && address < end; }
    };
    Gap gap_around(uint32_t address) const;
    bool may_run(uint32_t address) const;
    bool looks_back(uint32_t back) const;
    bool go(Context& ctx, uint8_t* base, uint32_t until, bool nested) const;
    bool idles(const uint8_t* base, uint32_t target, uint32_t jump) const;

    const FunctionTable<Context>* table_;
    InterpreterOptions options_;
};

// In the library, one for each processor and memory of a console: <R3000Context, ps1::Memory>, <R3000Context, ps2::IopMemory>, <R5900Context, ps2::EeMemory>, <AllegrexContext, psp::Memory>,
// <Vr4300Context, n64::Memory>. For another memory: src/legacy/mips/interp/run.hpp, and `template class nue::legacy::mips::Interpreter<...>;` in a .cpp file.

}  // namespace nue::legacy::mips
