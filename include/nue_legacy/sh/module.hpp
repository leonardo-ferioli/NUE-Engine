// What nue_sh_recomp writes about the code it translated: one CodeModule per run of the tool, defined in `<name>.module.cpp` and declared in `<name>.h` as
// `extern const nue::legacy::sh::CodeModule <prefix>module;`.
//
// Code is kept by section, never by absolute address alone: a Saturn game loads one program file after another at the same address, and a Dreamcast game copies its exception handlers to where VBR points. The
// bridge gives the sections that are in memory now to its FunctionTable; CodeCatalogue (catalogue.hpp) finds which one arrived.
#pragma once

#include "nue_legacy/sh/context.hpp"

namespace nue::legacy::sh {

inline constexpr uint32_t kCodeModuleVersion = 1;

struct CodeEntry {
    uint32_t offset;                    // of the function's first instruction, from the start of its section
    uint32_t size;                      // from there to the end of its last block. The function can also be entered at any of its labels inside [offset, offset + size)
    Function* function;
};
struct CodeRange { uint32_t offset, size; };

struct CodeSection {
    const char* name;                   // of the program file, as the project calls it
    uint32_t address;                   // where it runs
    uint32_t size;                      // bytes as loaded
    uint64_t hash;                      // code_hash of those bytes, `ignored` left out
    const CodeEntry* entries;           // by offset
    uint32_t entry_count;
    const CodeRange* ignored;           // bytes that the program changes before the code runs (a pool word that is patched, data in front of the code), by offset
    uint32_t ignored_count;
    bool resident;                      // it is in memory from the start and nothing takes its place: the bridge registers it without looking
};

struct CodeModule {
    uint32_t version;                   // kCodeModuleVersion
    Profile profile;
    const char* name;
    uint32_t entry;                     // of the program; 0 when it has none
    const CodeSection* sections;
    uint32_t section_count;
};

// FNV-1a, 64 bits, over the bytes; those of `ignored` (by offset) count as zero.
inline uint64_t code_hash(const uint8_t* bytes, uint32_t size, const CodeRange* ignored = nullptr, uint32_t ignored_count = 0) {
    uint64_t h = 0xCBF29CE484222325ull;
    uint32_t next = 0;
    for (uint32_t at = 0; at < size; ++at) {
        while (next < ignored_count && at >= ignored[next].offset + ignored[next].size) ++next;
        const bool skip = next < ignored_count && at >= ignored[next].offset;
        h = (h ^ (skip ? 0u : bytes[at])) * 0x100000001B3ull;
    }
    return h;
}

}  // namespace nue::legacy::sh
