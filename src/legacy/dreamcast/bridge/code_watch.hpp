// Which translated programs are in memory, as the program and its transfers let it be known. Three kinds of sign, and each says something else:
//   a transfer ended            these bytes are new: looked at at once
//   a cache instruction         this line went from the operand cache to memory. Data does it all the time, code only before the instruction cache is emptied: remembered until then
//   the instruction cache       of one line: that line is new. Of everything: something is new, and programs do it every frame whether it is or not
// Stores say nothing, and nobody watches them. What no sign tells comes out at a call that finds nothing (Machine::missing).
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/sh/catalogue.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::bridge {

class CodeWatch {
public:
    CodeWatch(sh::FunctionTable& functions, sh::CodeCatalogue& catalogue, machine::Clock& clock, sh::CodeCatalogue::Memory memory);
    ~CodeWatch();
    CodeWatch(const CodeWatch&) = delete;
    CodeWatch& operator=(const CodeWatch&) = delete;

    uint64_t interval;                                             // all of memory is looked at at most once in this time
    size_t most_ranges = 16;                                       // of lines that were written back. More than that is a program at work on its data, and says nothing about code

    // Addresses are those of main memory at 0x8C000000.
    void arrived(uint32_t address, uint32_t bytes);
    void written_back(uint32_t address);                           // the 32 bytes around it
    void emptied(uint32_t address);
    void emptied();

private:
    struct Range { uint32_t begin, end; };
    bool touches(const sh::CodeSection& section, uint32_t address, uint32_t bytes) const;
    bool starts_the_same(const sh::CodeSection& section) const;
    void look();

    sh::FunctionTable& functions_;
    sh::CodeCatalogue& catalogue_;
    machine::Clock& clock_;
    sh::CodeCatalogue::Memory memory_;
    std::vector<Range> written_;
    bool scattered_ = false;                                       // there were more than most_ranges
    bool looked_ = false;
    uint64_t when_ = 0;                                            // of the last look at everything
    machine::Event later_;                                         // the one that is owed
};

}  // namespace nue::legacy::dreamcast::bridge
