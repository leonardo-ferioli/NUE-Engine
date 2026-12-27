// The program as the analysis reads it: the instructions of each code section, decoded once and only where somebody asks, what a relocation says about a word, and which addresses hold no code of the
// program at all (imports, and what the configuration calls data).
#pragma once

#include "config/config.hpp"
#include "decode/instruction.hpp"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace nue::legacy::mips::recomp::analyser {

// One code section: the whole words that the file has for it. What comes after them in memory is zero until the program writes there.
class Code {
public:
    Code(const Program& program, uint32_t section);

    uint32_t section = 0;                                        // index in Program::sections
    uint32_t begin = 0, end = 0;                                 // addresses

    bool has(uint32_t address) const { return address - begin < end - begin && !(address & 3); }
    uint32_t word(uint32_t address) const { return words_[(address - begin) >> 2]; }
    const Instruction& at(uint32_t address) const;               // stays where it is

private:
    Profile profile_;
    std::vector<uint32_t> words_;
    mutable std::vector<std::unique_ptr<Instruction[]>> pages_;  // 1024 instructions each; those without a descriptor were not decoded yet
};

class Image {
public:
    Image(const Program& program, const Config& config);

    const Program& program;
    const Config& config;
    std::vector<Code> code;                                      // of the sections that are code, in the program's order

    int code_of(uint32_t section) const { return section < numbers_.size() ? numbers_[section] : -1; }       // index in `code`, or -1
    std::vector<unsigned> holders(uint32_t address) const;       // the code sections that have an instruction at this address: several, when overlays share it
    bool imported(uint32_t address) const { return imports_.count(address) != 0; }
    bool excluded(uint32_t address) const;                       // in a not_code range
    bool word(uint32_t section, uint32_t address, uint32_t* out) const;       // of any section
    bool any_word(uint32_t address, uint32_t* out) const;        // of the first section that has it
    const ProgramRelocation* relocation(uint32_t section, uint32_t address) const;

private:
    std::vector<int> numbers_;
    std::set<uint32_t> imports_;
    std::map<uint32_t, uint64_t> excluded_;                      // begin -> end of the not_code ranges; they do not touch
    std::vector<std::vector<ProgramRelocation>> relocations_;    // by section, then by offset
};

// addiu sp, sp, -n: a function makes room for its frame.
bool makes_frame(uint32_t word);
// The beginning of a function that keeps registers on the stack: it makes a frame and stores ra or a saved register there, before anything jumps.
bool prologue(const Code& code, uint32_t address);

}  // namespace nue::legacy::mips::recomp::analyser
