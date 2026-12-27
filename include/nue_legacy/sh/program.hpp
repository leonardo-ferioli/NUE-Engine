// A guest program as nue_sh_recomp and the loaders see it. These consoles have no executable format: a program file is a flat image copied to an address that only the header of the disc, or the game's own
// code, knows. So a Program is a list of images with what the project knows about them: addresses of functions, copies that the game makes, places that change.
//
// save() and load() write and read it as a file, `.nshp`, which is what a console's `nue_<console>_program` tool gives to the recompiler. The file holds the game's code: it is made from the project's own
// disc on the developer's machine and is never part of NUE.
#pragma once

#include "nue_legacy/sh/profile.hpp"

#include <string>
#include <vector>

namespace nue::legacy::sh {

struct ProgramRange { uint32_t address = 0, size = 0; };

struct ProgramSection {
    std::string name;                  // of the file it came from
    uint32_t address = 0;              // where it is loaded, and runs
    std::vector<uint8_t> bytes;        // as loaded
    bool code = true;
    bool resident = false;             // there from the start (CodeSection::resident)
    std::vector<ProgramRange> ignored; // by address: bytes of code or literals that the program changes before they run. They are not among CodeSection::checked
};
struct ProgramFunction { std::string name; uint32_t section = 0; uint32_t address = 0, size = 0; };          // size 0: not known; name empty: only the address is known

struct Program {
    Profile profile = Profile::none;
    std::string name;
    uint32_t entry = 0;                // 0: none
    std::vector<ProgramSection> sections;                              // several may share addresses: programs that take each other's place
    std::vector<ProgramFunction> functions;

    // The section whose bytes hold `address`: the first one, when several do.
    const ProgramSection* section_at(uint32_t address) const;
    // From one section, in the guest's byte order; false outside of it.
    bool read_half(uint32_t section, uint32_t address, uint16_t* out) const;
    bool read_word(uint32_t section, uint32_t address, uint32_t* out) const;

    std::vector<uint8_t> save() const;
    static bool load(const uint8_t* data, size_t bytes, Program* out, std::string* error);
    bool save_file(const std::string& path) const;
    static bool load_file(const std::string& path, Program* out, std::string* error);
};

}  // namespace nue::legacy::sh
