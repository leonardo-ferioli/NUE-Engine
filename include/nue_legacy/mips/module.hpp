// What nue_mips_recomp writes about the code it translated: one CodeModule per run of the tool, defined in `<name>.module.cpp` and declared in `<name>.h` as
// `extern const nue::legacy::mips::CodeModule<Context> <prefix>module;`.
//
// Code is kept by section and offset, never by absolute address alone, because on these consoles different code lives at the same address at different times (overlays) and
// some of it can be loaded anywhere. The bridge gives the sections that are in memory now to its FunctionTable, and binds the imports.
#pragma once

#include "nue_legacy/mips/context.hpp"

namespace nue::legacy::mips {

inline constexpr uint32_t kCodeModuleVersion = 1;

template <class Context> struct CodeEntry {
    uint32_t offset;                    // of the function's first instruction, from the start of its section
    uint32_t size;                      // bytes. With checked_returns the function can also be entered at any of its labels inside [offset, offset + size)
    Function<Context>* function;
};

template <class Context> struct CodeSection {
    const char* name;
    uint32_t address;                   // where it was linked; where it runs, unless it is relocatable
    uint32_t size;
    uint64_t key;                       // where the bytes come from: the ROM offset on the Nintendo 64, a number the project gives to an overlay elsewhere
    uint64_t hash;                      // code_hash of the bytes as they are in memory after loading, with every relocated instruction taken as 0
    const CodeEntry<Context>* entries;  // by offset
    uint32_t entry_count;
    bool resumable;                     // made with checked_returns: its functions can be entered at any label
    uint32_t* placed;                   // where it is now: generated code reads it for relocated addresses. Null when the section is not relocatable
    const uint32_t* relocated;          // offsets of the instructions that a loader changes, for the hash
    uint32_t relocated_count;
};

// A function that the program takes from outside. `address` is the guest address of its stub (or of the function that is replaced).
struct ImportStub {
    const char* library;                // "sceDisplay", "libsd", "libultra", "" when there is none
    const char* name;                   // "" when only the number is known
    uint32_t id;                        // PSP: NID. PlayStation 2 I/O modules: ordinal. Otherwise 0
    uint32_t address;
};

template <class Context> struct CodeModule {
    uint32_t version;                   // kCodeModuleVersion
    Profile profile;
    bool checked_returns;
    const char* name;
    uint32_t entry, gp;                 // of the program; 0 when it has none
    const CodeSection<Context>* sections;
    uint32_t section_count;
    const ImportStub* imports;
    Function<Context>** import_slots;   // one for each import: generated code calls through them, and the table gives them the stubs' addresses. bind_imports fills them
    uint32_t import_count;
};

// FNV-1a, 64 bits, over whole instructions; those listed in `relocated` (ascending offsets) count as zero.
inline uint64_t code_hash(const uint8_t* bytes, uint32_t size, const uint32_t* relocated = nullptr, uint32_t relocated_count = 0) {
    uint64_t h = 0xCBF29CE484222325ull;
    uint32_t next = 0;
    for (uint32_t at = 0; at + 4 <= size; at += 4) {
        while (next < relocated_count && relocated[next] < at) ++next;
        const bool skip = next < relocated_count && relocated[next] == at;
        for (uint32_t i = 0; i < 4; ++i) h = (h ^ (skip ? 0u : bytes[at + i])) * 0x100000001B3ull;
    }
    return h;
}

// Gives every import its host function. `find(const ImportStub&)` returns a Function<Context>* or null; a null one gets `unbound`, which must stop and say which it was
// (ctx.pc is the stub's address). Returns how many were not found.
template <class Context, class Find>
uint32_t bind_imports(const CodeModule<Context>& module, Function<Context>* unbound, Find&& find) {
    uint32_t missing = 0;
    for (uint32_t i = 0; i < module.import_count; ++i) {
        Function<Context>* f = find(module.imports[i]);
        if (!f) { f = unbound; ++missing; }
        module.import_slots[i] = f;
    }
    return missing;
}

}  // namespace nue::legacy::mips
