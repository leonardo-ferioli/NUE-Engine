// What one instruction does to the way through a function and to the four flags. The passes and the emitter ask here, so that all of them follow the same paths.
#pragma once
#include "a32/analyse/function.hpp"

namespace nue::legacy::arm::tool::a32 {

enum : uint32_t { kN = 8, kZ = 4, kC = 2, kV = 1, kNZCV = 15 };

// Where the guest goes from an instruction: the analysis' word (Site), or what the instruction says by itself where the analysis said nothing.
struct Transfer {
    enum Kind : uint8_t { None, Jump, Call, Return, Switch, ExceptionReturn, Stop };
    Kind kind = None;
    bool certain = false;               // the target stands in the instruction. Otherwise it is what the analysis expects, and the text compares before it relies on it
    bool links = false;                 // a jump that writes the return address all the same: Thumb's bl as a far branch
    uint32_t target = kUnknown;         // a key
    uint32_t back = 0;                  // Call: the key where the guest goes on
    const std::vector<uint32_t>* targets = nullptr;         // Switch: keys. Call: the callee reads a table behind the call and comes back at one of these, not at `back`
};
Transfer transfer(const CodeFunction& function, const Instr& i, const Image& image);

// Does the guest ever go on at i.end()?
bool falls(const Instr& i, const Transfer& t);

// What a key is to a function: a place inside it, the start of another one of the program, or neither.
enum class Reach : uint8_t { Here, Function, Elsewhere };
Reach reach(const CodeFunction& function, const Analysis& analysis, uint32_t key);

// ---- the flags kN, kZ, kC, kV
uint32_t condition_flags(uint32_t cond);                    // that a condition reads
uint32_t flags_read(const Instr& i);                        // by the instruction itself, beside its condition
uint32_t flags_written(const Instr& i);                     // when it runs. A shift by register may leave C as it was: C is among them
uint32_t flags_replaced(const Instr& i);                    // the same without what it may leave

}  // namespace nue::legacy::arm::tool::a32
