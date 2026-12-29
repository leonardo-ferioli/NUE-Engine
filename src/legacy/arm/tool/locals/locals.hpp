// Guest registers in local variables, for both sets of instructions. At the head of a function the registers it needs are loaded into locals; before everything that lets
// others see the context the changed ones are stored, behind it the ones that are read again are loaded. README.md in this folder says how, and what it costs.
//
// The set brings the words (Machine: a32/passes/locals.cpp, a64/passes/locals.cpp). The list is closed: a word that is not in it leaves the function as it was.
#pragma once
#include "tool/locals/graph.hpp"

#include <bitset>
#include <memory>

namespace nue::legacy::arm::tool::locals {

inline constexpr uint32_t kMost = 72;                   // registers that a set can have
using Set = std::bitset<kMost>;                         // of registers, by the numbers of the Machine

// What the options say.
struct Ways {
    uint32_t general = 0, vectors = 0;                  // at most so many of each; 0: none. The flags come with the general ones
    bool convention = false;                            // a call keeps what the calling convention says that it keeps, and flags do not outlive it
    bool pages = false;                                 // an access of memory may go to a device, which may look at the registers
};

// What a macro or a function of the text does to the context, beside what its arguments say.
struct Word {
    Set sees;                                           // stored before it if they changed
    Set changes;                                        // the context has new ones behind it
    Set reads, writes;                                  // it works on these itself, and there is a form of it for locals
    bool leaves = false;                                // does not go on behind it
    bool rare = false;                                  // where the guest stops: what it costs there does not count
    bool poll = false;                                  // A32_POLL: all of that, but only when its time is over
    enum Memory : uint8_t { None, Read, Write, Both, Aligned } memory = None;      // Read to Both: with Ways::pages; Aligned: stops if the address is not
};

// A name of the context at some token: `c.r[3]`, `c.n == c.o`.
struct Place {
    enum Kind : uint8_t { Unknown, Other, Register } kind = Unknown;    // Other: a field that stays in the context
    uint32_t number = 0;                                // the register
    uint32_t tokens = 0;                                // how long the name is
    std::string local, target;                          // what stands there instead; what does when it is assigned to, if that is something else
    bool written = true;                                // it may be assigned to, or handed on by reference
};

class Machine {
public:
    explicit Machine(const Ways& ways) : ways_(ways) {}
    virtual ~Machine() = default;
    const Ways& ways() const { return ways_; }

    virtual std::string_view function() const = 0;                              // the macro in front of a function's name
    virtual uint32_t registers() const = 0;
    virtual Place place(const Text& text, size_t token) const = 0;              // at the word `c` with a dot behind it
    virtual const Word* word(std::string_view name) const = 0;                  // null: not in the list
    virtual bool reference(uint32_t reg) const { (void)reg; return false; }     // functions take it by reference and write it
    virtual bool rounds(std::string_view name) const = 0;                       // a function whose answer depends on the mode that the host's processor is in
    // The form of a word with reads or writes for locals: another name, and what stands where `c` stood.
    virtual std::string local_word(std::string_view name) const { return std::string(name); }
    virtual std::string local_context() const { return "c"; }
    // Around the value of `c.v[3] = value;` when the local is of another type.
    virtual std::string_view around_value(uint32_t reg) const { (void)reg; return {}; }

    virtual std::string declaration(uint32_t reg, bool loaded) const = 0;       // "uint32_t r0_ = c.r[0];"
    virtual std::string load(uint32_t reg) const = 0;                           // "r0_ = c.r[0];"
    virtual std::string store(uint32_t reg) const = 0;                          // "c.r[0] = r0_;"
    virtual std::vector<std::string> names(uint32_t reg) const = 0;             // the locals that it becomes
    // In front of a statement: `store` runs if its access of memory goes to a device, or, for Aligned, if the word stops there. `arguments`: those of the word; `last`: the
    // highest address of the accesses that this one speaks for.
    virtual std::string guard(Word::Memory kind, const std::vector<std::string>& arguments, const std::string& last, const std::string& store) const = 0;
    // In place of the word that polls: the same, with `store` before the console is asked and `load` when it has answered.
    virtual std::string poll(const std::vector<std::string>& arguments, const std::string& store, const std::string& load) const = 0;
    // Which of them are kept: `gain` is what each would save, in loads and stores by how often they run.
    virtual Set choose(const std::vector<double>& gain) const = 0;

private:
    Ways ways_;
};

// The registers of from..from + count that save most, at most so many, and none that saves nothing.
Set best(const std::vector<double>& gain, uint32_t from, uint32_t count, uint32_t most);

struct Result {
    bool changed = false;
    std::string refused;                                // why the function stays as it is; empty when it was understood
    Set kept;
    uint32_t loads = 0, stores = 0;                     // written into the text
};
Result to_locals(const Machine& machine, std::string& text);

// The two sets, and what a file of theirs needs behind its includes when a function in it keeps registers.
std::unique_ptr<Machine> a32_machine(const Ways& ways);         // a32/passes/locals.cpp
std::unique_ptr<Machine> a64_machine(const Ways& ways);         // a64/passes/locals.cpp
extern const std::string_view a32_helpers, a64_helpers;

}  // namespace nue::legacy::arm::tool::locals
