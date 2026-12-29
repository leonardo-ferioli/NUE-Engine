// A shared library for 64-bit ARM, as clang and lld make it: enough of the format to load it like a module of the console.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace a64_compiled {

// How a word of the image comes to its value. The names are those of the ELF format for the processor, without R_AARCH64_.
enum Relocation_type : uint32_t { ABS64 = 257, GLOB_DAT = 1025, JUMP_SLOT = 1026, RELATIVE = 1027, TLS_TPREL64 = 1030, TLSDESC = 1031 };

struct Symbol {
    std::string name;
    uint64_t value = 0, size = 0;       // of a thread-local variable: from the start of the block
    bool defined = false, function = false, thread_local_ = false;
};
struct Relocation { uint64_t at = 0; uint32_t type = 0, symbol = 0; int64_t addend = 0; };

struct Library {
    nue::legacy::arm::Program program;  // what the recompiler gets: segments, relocations inside the image, imports, the index of unwind tables, exported functions
    std::vector<Symbol> symbols;        // those that other modules may see. The first one is none
    std::vector<Relocation> relocations;
    struct { uint64_t address = 0, bytes = 0, size = 0, align = 1; } threads;       // what the thread-local variables of every thread begin as
    std::vector<uint64_t> constructors; // where the pointers to them are
    uint64_t eh_frame = 0, eh_frame_size = 0;

    const Symbol* find(const std::string& name) const;
};

bool read_library(const std::string& path, Library& to, std::string* error);

}  // namespace a64_compiled
