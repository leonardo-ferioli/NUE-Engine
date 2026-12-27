// What the text of every function needs to know about the whole output: the C++ name of each function, the number of each section in the module, which instructions a loader changes and what they name, which
// addresses are imports. Made once from the program and the analysis (output.cpp); the units and the files read it.
#pragma once

#include "analyse/analysis.hpp"

#include <map>
#include <string>
#include <vector>

namespace nue::legacy::mips::recomp {

// A name that C++, the C library of the host and the generated code itself leave free, made of `name`; the prefix comes first. "" when nothing is left of it. out_names.cpp
std::string identifier(const std::string& prefix, const std::string& name);
// One for each function of the analysis, all different: the name somebody gave it, or sub_XXXXXXXX. Functions that would get the same one (overlays at one address, two `static` functions) get their section's
// name after it, all of them, and then their address.
std::vector<std::string> function_names(const Program& program, const Config& config, const Analysis& analysis);

class Layout {
public:
    // All three must outlive it.
    Layout(const Program& program, const Config& config, const Analysis& analysis);

    const Program& program;
    const Config& config;
    const Analysis& analysis;

    const std::string& name(size_t function) const { return names_[function]; }
    std::string call(size_t function) const;                                      // as a call names it: a function with a name of its own may be called like something of NUE

    // The sections of the module: the code sections, and every other one that can be loaded anywhere (the bridge has to say where it is now), without the empty ones.
    struct Section { uint32_t index = 0, size = 0; std::vector<uint32_t> relocated; };       // index in Program::sections; bytes that a loader brings; CodeSection::relocated
    static constexpr uint32_t kNone = 0xFFFFFFFF;
    const std::vector<Section>& sections() const { return sections_; }
    uint32_t number(uint32_t section) const { return numbers_[section]; }         // in the module; kNone

    // An address in a section, as C++: 0x80010000u, or where the section is now when it can be loaded anywhere.
    std::string place(uint32_t section, uint32_t address) const;
    std::string place_in(uint32_t section, uint32_t offset) const { return place(section, program.sections[section].address + offset); }
    // The relocation of the word at `address` in `section`, or null.
    const ProgramRelocation* relocation(uint32_t section, uint32_t address) const;
    bool moves(const ProgramRelocation& r) const { return program.sections[r.target_section].relocatable; }

    // What a direct jump or call from a function (its index) to `address` finds. `i` is the instruction, null when control just runs on into `address`.
    struct Target { enum class Kind : uint8_t { function, import, table } kind = Kind::table; size_t index = 0; std::string address; };      // index of the function or import; the address as C++
    Target target(size_t from, uint32_t address, const Instruction* i) const;
    // Whether `address` is in a code section and no function begins there.
    bool middle(uint32_t address) const;

private:
    bool inside(uint32_t section, uint32_t address) const { return address - program.sections[section].address < program.sections[section].size; }

    std::vector<std::string> names_;
    std::vector<Section> sections_;
    std::vector<uint32_t> numbers_;
    std::vector<const ProgramRelocation*> relocations_;                           // by section, then by offset
    std::map<uint32_t, size_t> imports_;
};

}  // namespace nue::legacy::mips::recomp
