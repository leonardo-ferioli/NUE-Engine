// Registers and flags of a generated function in C++ variables (--fast, Config::registers_in_locals). The rules, what stays in the context, and numbers:
// notes/speed.md.
//
// emit_function.cpp writes a function as always and hands its text over in pieces, one per instruction. in_locals() writes them again: c.r[n], c.v[n] and the
// flags become own.r[n], own.v[n] and so on, where `own` is an X64Context of the function itself. Its address goes to nobody who is not inlined, so the compiler
// takes it apart and keeps the parts in registers. The context still gets a register before anybody else can look at it, and `own` gets it again after somebody
// changed it.
#pragma once
#include "../analyse/program.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nue::x64recomp {

// Registers as bits: n is general register n, 16 + n the lower half of vector register n.
uint64_t register_of(const ZydisDecodedOperand& operand);      // 0: neither of the two
// What a function gives back as it found it, but for rsp: a guest whose stack pointer is another one after a call has switched stacks.
uint64_t kept_by(Abi abi);

// Of those, the ones that some function of the image does not give back: code written by hand, and the parts of a function that a compiler cut in two. Whoever
// calls one of them reads the register again.
class CalleeChanges {
public:
    static constexpr uint64_t kMode = uint64_t(1) << 32;       // it may change how floats are rounded: it has ldmxcsr, or calls somebody unknown
    explicit CalleeChanges(const Program& program);            // recomp/output.cpp. Decodes the image once more, on Config::jobs threads
    uint64_t of(uint64_t rva) const { const auto it = changed_.find(rva); return it == changed_.end() ? 0 : it->second; }

private:
    std::unordered_map<uint64_t, uint64_t> changed_;           // only the functions that change one
};

// The text of one instruction, or of a jump that is there because memory order is not the order things run in.
struct Piece {
    const Step* step = nullptr;      // null: such a jump
    uint64_t on = kNone;             // and where it goes
    std::string_view label;          // "L_1090:;\n", or empty
    std::string_view text;           // whole lines
};

// The same function with its registers in `own`: the lines between the first and the last of the function. Not for functions with resume points, which anybody can
// enter with nothing but the context. False: the text has something this does not know, `why` names it, and the function stays as it was.
bool in_locals(const Program& program, const Function& function, const CalleeChanges& changes, const std::vector<Piece>& pieces, std::string& out,
               std::string& why);

}  // namespace nue::x64recomp
