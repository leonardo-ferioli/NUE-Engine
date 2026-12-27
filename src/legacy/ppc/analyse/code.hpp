// The code of a program, each word decoded once. The analysis looks at every instruction several times and a program may have thirty million of them, so every
// executable section keeps the operation of each word and, next to it, a byte of marks, in which the parts of the analysis tell each other what they found.
#pragma once
#include "recomp/unit.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nue::legacy::ppc::tool::analysis {

enum Mark : uint8_t {
    kReached = 1,               // an instruction on a path from the start of a function
    kBlock = 2,                 // something jumps here
    kTable = 4,                 // a word of a jump table that lies in the code
    kCalled = 8,                // what a word that looks like a call names. That word may be data: alone it makes no function, it settles doubts
    kStart = 16,                // a function starts here, or one that the system or the port provides
    kRefused = 32,              // looked at as the start of a function, and it is none
};

class Code {
public:
    struct Part {               // one executable section
        uint32_t begin = 0, end = 0;
        const uint8_t* bytes = nullptr;
        std::vector<Op> ops;
        std::vector<uint8_t> marks;
    };

    explicit Code(const Unit& unit);

    const std::vector<Part>& parts() const { return parts_; }          // by address
    const Part* part(uint32_t address) const { const size_t n = index(address); return n < parts_.size() ? &parts_[n] : nullptr; }
    bool has(uint32_t address) const { return (address & 3) == 0 && index(address) < parts_.size(); }
    // Outside the code there are zeros, which are no instruction, and no marks.
    uint32_t word(uint32_t address) const;
    Op op(uint32_t address) const { const Part* p = part(address); return p ? p->ops[(address - p->begin) / 4] : Op::invalid; }
    Insn at(uint32_t address) const { return Insn{word(address), address, op(address)}; }
    bool is(uint32_t address, unsigned marks) const { const Part* p = part(address); return p && (p->marks[(address - p->begin) / 4] & marks) != 0; }
    void mark(uint32_t address, Mark mark);

private:
    size_t index(uint32_t address) const;                               // parts_.size(): none
    std::vector<Part> parts_;
    mutable size_t last_ = 0;                                           // what is asked next is mostly where the last thing was
};

}  // namespace nue::legacy::ppc::tool::analysis
