// A guest executable as the recompiler wants it: what a loader found in its file, with no trace of the file's format. The loader's tool writes it to a folder
// (program.txt, readable and comparable, next to image.bin) and nue_x86_recomp reads it from there.
#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::x86 {

struct Section {
    std::string name;
    uint32_t address = 0;
    uint32_t size = 0;                  // in memory; what lies past the bytes is zero
    bool execute = false, write = false;
    std::vector<uint8_t> bytes;         // as in the file
};
struct ImportSlot {                     // a word of memory that holds the address of something of the system when the program runs
    uint32_t slot = 0;
    std::string name;                   // "xboxkrnl:277" or "kernel32.dll:Sleep": for messages, and for the lists of the configuration
    bool data = false;                  // the address of a variable
    bool returns = true;                // false: a call through it does not come back
};

struct Program {
    std::string name = "game";          // an identifier: the prefix of the generated functions
    uint32_t entry = 0;
    std::vector<Section> sections;
    std::vector<ImportSlot> imports;
    std::vector<uint32_t> functions;    // places the file itself says are functions (exports, TLS callbacks)

    const Section* find(uint32_t address) const;                                 // the section an address is in
    std::span<const uint8_t> bytes(uint32_t address, uint32_t count) const;      // empty when they are not all in the file
    bool executable(uint32_t address) const { const Section* s = find(address); return s && s->execute; }
};

uint64_t code_hash(const Program& program);         // of the executable sections
uint64_t code_hash(uint64_t seed, std::span<const uint8_t> bytes);              // one section of it, in order of address; the first seed is 0
bool save(const Program& program, const std::filesystem::path& folder, std::string* error = nullptr);
bool load(const std::filesystem::path& folder, Program& program, std::string* error = nullptr);

}  // namespace nue::legacy::x86
