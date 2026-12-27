// A second opinion: armajitto's interpreters of the ARM7TDMI and the ARM946E-S (third_party/armajitto), one instruction at a time, on the state of state.hpp. Nothing of
// NUE's decoder or emitter is in them.
//
// They are wrong in a few places, or follow what one processor does for both. Where SingleStepTests recorded something else, its answer is the one that counts: oracle.cpp
// has each of these corrections with its reason, and the test a32/single_step runs every recorded case through here too, with them and without: each is needed, and together
// they are enough. README.md has the list.
#pragma once
#include "nue_legacy/arm/program.hpp"
#include "suites/a32/state.hpp"

#include <cstdint>
#include <memory>

namespace arm_suite {

// What lies around the processor. Data addresses are multiples of the size; false: there is nothing at that address.
class Memory {
public:
    virtual ~Memory() = default;
    virtual uint32_t fetch(uint32_t address, uint32_t bytes) = 0;               // an instruction
    virtual bool read(uint32_t address, uint32_t bytes, uint32_t& value) = 0;
    virtual bool write(uint32_t address, uint32_t bytes, uint32_t value) = 0;
};

// The corrections of oracle.cpp.
enum class Correction : uint32_t { None, StoredBase, UserBase, IntoPc, Status, OddHalfword, UserTransfer, Coprocessor14, Count };
const char* correction_name(Correction k);

class Oracle {
public:
    Oracle(Memory& memory, bool v5) : memory_(memory), v5_(v5) {}
    virtual ~Oracle() = default;
    Oracle(const Oracle&) = delete;
    Oracle& operator=(const Oracle&) = delete;

    // The instruction at s.r[15]. False: it asked for memory where there is none, and what the state says now means nothing.
    bool step(State& s);
    Correction corrected() const { return kind_; }                              // what the last step needed, or might have
    void as_it_is(bool on) { as_it_is_ = on; }                                  // the interpreter without corrections: to show what they are for
    // Until the guest arrives at an address, or false: memory that is not there, or more instructions than `most`.
    bool run(State& s, uint32_t until, uint32_t most);

    // The system coprocessor of the ARM946E-S, by the number crn << 8 | crm << 4 | op2.
    virtual uint32_t coprocessor_read(uint32_t) { return 0; }
    virtual void coprocessor_write(uint32_t, uint32_t) {}

protected:
    virtual void execute(State& s, uint32_t word) = 0;                          // the interpreter's own work: `word` at s.r[15], its condition holds
    uint32_t data_read(uint32_t address, uint32_t bytes);
    void data_write(uint32_t address, uint32_t bytes, uint32_t value);

private:
    void block(State& s, uint32_t w);
    void into_pc(State& s, uint32_t w);
    void status(State& s, uint32_t w);
    void odd_halfword(State& s, uint32_t w);

    Memory& memory_;
    bool v5_, missing_ = false, as_it_is_ = false;
    Correction kind_ = Correction::None;
    uint32_t writes_ = 0, corrected_ = ~0u, correction_ = 0;                    // the store that is given another value: which one, counted from 0
};

std::unique_ptr<Oracle> interpreter(nue::legacy::arm::Isa isa, Memory& memory); // V4T or V5TE
std::unique_ptr<Oracle> interpreter_v4t(Memory& memory);                        // v4t.cpp
std::unique_ptr<Oracle> interpreter_v5te(Memory& memory);                       // v5te.cpp

}  // namespace arm_suite
