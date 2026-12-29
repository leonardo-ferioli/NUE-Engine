// Registers, flags and memory as values, along one way through a function: what each instruction makes of them, and what a branch that was taken or not says about them.
#pragma once
#include "a64/analyse/values.hpp"

#include <array>

namespace nue::legacy::arm::tool::a64::find {

// What is known because a conditional branch went one way.
struct Condition {
    enum Kind : uint8_t { Flags, Zero, Bit } kind = Flags;
    Value what = nullptr;                                   // the flags; the value that is compared with zero; the value whose bit counts
    uint32_t number = 0;                                    // the condition; 32 or 64; the bit
    bool holds = false;                                     // the condition is true; the value is zero; the bit is set
};

class State {
public:
    explicit State(Pool& pool);
    std::array<Value, 32> regs;                             // 31 is sp
    std::vector<Condition> conditions;

    Value get(uint32_t r, uint32_t size, bool sp = false) const { return r == 31 && !sp ? pool_.constant(0) : size == 64 ? regs[r] : pool_.low(regs[r]); }
    void step(uint32_t word, uint32_t offset);              // everything but branches; bl and blr as the calls that they are
    void edge(uint32_t word, bool taken);                   // b.cond, cbz, cbnz, tbz, tbnz
private:
    struct Stored { Value base; uint64_t offset; uint32_t bytes; Value value; };
    void set(uint32_t r, uint32_t size, Value v, bool sp = false) { if (r != 31 || sp) regs[r] = size == 64 ? v : pool_.zero(v); }
    void lose(uint32_t r, uint32_t size = 64, bool sp = false) { set(r, size, pool_.unknown(), sp); }
    void lose_memory() { ++epoch_; stored_.clear(); }
    void lose_all();
    void call();
    void store(Value address, uint32_t bytes, Value v);
    Value load(uint32_t bytes, bool sign, uint32_t size, Value address);
    void immediate(uint32_t w, uint32_t offset);
    void registers(uint32_t w);
    void memory(uint32_t w, uint32_t offset);
    void vector(uint32_t w);

    Pool& pool_;
    Value flags_ = nullptr;                                 // null: not known
    uint32_t epoch_ = 0;                                    // how often memory has changed: loads of different epochs are different values
    std::vector<Stored> stored_;                            // in this epoch; none overlaps another
};

}  // namespace nue::legacy::arm::tool::a64::find
