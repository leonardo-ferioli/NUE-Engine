// A guest executable as the recompiler wants it: what the loader of a console found in its file, with no trace of the file's format. The loader's tool writes it
// to a folder (program.txt, readable and comparable, next to image.bin) and nue_ppc_recomp reads it from there. The loader of the running game uses the same
// code, so both see the same addresses.
#pragma once
#include "nue_legacy/ppc/module.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ppc {

// In place of a target's section: only the game's own linker knows where this goes (a REL that calls another REL). The generated code reads the word the linker
// wrote, in guest memory, each time it gets there.
inline constexpr uint32_t kPpcLinked = 0xFFFFFFFEu;

struct Section {
    std::string name;
    uint32_t address = 0;               // in a relocatable program: 0, offsets count from the section's start. Its number is its place in `sections`, empty ones included
    uint32_t size = 0;                  // in memory; what lies past the bytes is zero
    bool execute = false, write = false;
    std::vector<uint8_t> bytes;         // as in the file, big-endian
};
struct FunctionSeed {                   // a place where a function begins
    uint32_t address = 0, section = kPpcAbsolute;
    uint32_t size = 0;                  // 0: not known, the analysis finds it
    std::string name;                   // "" when the file does not say
};
struct Import {                         // an address that calls into the system, or data the system owns
    uint32_t address = 0;               // what the program calls: an import slot, or a stub (which is then not translated)
    std::string library, name;          // name: "" when only `id` is known
    uint32_t id = 0;                    // PlayStation 3: the hash of the name
    bool data = false;
};
struct Target {                         // a branch, or a pair of immediates, whose word does not tell where it goes: a relocation does
    uint32_t at = 0, section = kPpcAbsolute;
    uint32_t target = 0, target_section = kPpcAbsolute;
    uint32_t type = 0;                  // R_PPC_*: 1 ADDR32, 3 to 6 ADDR16 and its _LO, _HI, _HA, 10 REL24, 11 REL14, 2 and 7 the absolute branches; `at` may name
                                        // the halfword of an immediate or its instruction
};
struct CodePointer { uint32_t at = 0, section = kPpcAbsolute, target = 0, target_section = kPpcAbsolute; };     // a word of data that holds a code address

struct Program {
    std::string name = "game";          // an identifier: the prefix of the generated functions
    Cpu cpu = Cpu::Cell;
    bool relocatable = false;           // the game decides where the sections go while it runs (REL)
    uint32_t entry = 0;                 // of code, never of a descriptor. Without meaning in a relocatable program: `functions` names its prolog
    uint32_t r2 = 0, r13 = 0;           // TOC or small data bases; 0: not known
    std::vector<Section> sections;
    std::vector<FunctionSeed> functions;
    std::vector<Import> imports;
    std::vector<Target> targets;
    std::vector<CodePointer> pointers;

    const Section* find(uint32_t address) const;                                 // the section an address is in (fixed programs)
    std::span<const uint8_t> bytes(uint32_t address, uint32_t count) const;      // empty when they are not all in the file
};

uint64_t code_hash(const Program& program);         // of the executable sections
bool save(const Program& program, const std::filesystem::path& folder, std::string* error = nullptr);
bool load(const std::filesystem::path& folder, Program& program, std::string* error = nullptr);

}  // namespace nue::legacy::ppc
