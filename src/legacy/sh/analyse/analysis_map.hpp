// One section of the program as the analysis looks at it: its instructions, decoded once, and what each halfword was found to be. Everything that finds code works on this and on walk.hpp.
#pragma once

#include "analyse/analysis.hpp"

#include <array>
#include <memory>

namespace nue::legacy::sh::recomp::discovery {

using isa::Instruction;
using isa::Op;

// What a halfword is. Several at once: a delay slot that is also a start; code that some routine loads as a literal.
enum Role : uint8_t {
    kStart = 1,                // an instruction begins here
    kSlot = 2,                 // somebody's delay slot. Says nothing about whether the program ever goes on from here
    kLiteral = 4,              // read relative to the program counter
    kTable = 8,                // part of a jump table
    kNotCode = 16,             // the configuration says so
    kCode = kStart | kSlot,
    kData = kLiteral | kTable
};

class SectionMap {
public:
    SectionMap(const Program& program, uint32_t index, const SectionConfig* config);

    const Program& program;
    const uint32_t index;                                        // in Program::sections
    const Profile profile;
    const uint32_t begin, bytes;

    bool code() const { return program.sections[index].code; }
    bool holds(uint32_t a, uint32_t n) const { return a - begin < bytes && bytes - (a - begin) >= n; }
    bool inside(uint32_t a) const { return !(a & 1) && holds(a, 2); }          // an instruction could be here
    uint32_t fold(uint32_t a) const { return code_address(program, index, a); }

    const Instruction& at(uint32_t a) const;                     // Op::invalid for what is no instruction, and outside of the section
    // Numbers as the guest reads them; only where holds() says yes.
    uint32_t byte(uint32_t a) const { return program.sections[index].bytes[a - begin]; }
    uint32_t half(uint32_t a) const;
    uint32_t word(uint32_t a) const;

    uint8_t role(uint32_t a) const { return holds(a, 1) ? roles_[(a - begin) / 2] : uint8_t(0); }
    void mark(uint32_t a, uint32_t n, uint8_t role);             // every halfword that [a, a + n) touches
    void forget();                                               // all but kNotCode
    bool is_data(uint32_t a) const { const uint8_t r = role(a); return (r & kData) && !(r & kCode); }

private:
    using Page = std::array<Instruction, 2048>;
    mutable std::vector<std::unique_ptr<Page>> pages_;           // decoded when somebody looks
    std::vector<uint8_t> roles_;                                 // by halfword
};

// A straight line from `a` to the first jump that always leaves, or `most` instructions of it, is code: every word decodes, slots hold what may be in a slot, and nothing of it is known as data.
bool reads_like_code(const SectionMap& map, uint32_t a, unsigned most = 64);

// The instruction at `a` is one that functions begin with: a push of a register that belongs to the caller, or of PR, or room on the stack.
bool opens_a_frame(const SectionMap& map, uint32_t a);

// Why the word at `slot` cannot be the delay slot of a jump; null when it can.
const char* refused_in_slot(const SectionMap& map, uint32_t slot);

// Leaves for good: nothing comes after its slot (rts, rte, bra, jmp, braf).
inline bool always_leaves(const Instruction& i) { return i.is(isa::kBranch) && !i.is(isa::kConditional) && !i.is(isa::kCall); }
inline uint32_t length(const Instruction& i) { return i.is(isa::kDelayed) ? 4 : 2; }        // with its slot

}  // namespace nue::legacy::sh::recomp::discovery
