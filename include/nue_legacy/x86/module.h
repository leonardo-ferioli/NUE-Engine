// What the recompiler writes about an image, for whoever puts it in memory: one `extern const X86Module <name>_module;` per program.
#pragma once
#include "nue_legacy/x86/function_table.hpp"

namespace nue::legacy::x86 {

inline constexpr uint32_t kX86CodeVersion = 1;       // grows when code of an older recompiler no longer fits these headers

struct X86FunctionEntry { uint32_t guest; uint32_t kind; X86Function* host; };

struct X86Module {
    uint32_t version;                   // kX86CodeVersion
    const char* name;
    uint32_t entry;                     // guest address of the program's entry point
    uint64_t code_hash;                 // code_hash() of the program it was made from (program.hpp): the loader compares it with what it put in memory
    const X86FunctionEntry* functions;
    uint32_t function_count;
};

// Registers every function and resume entry. Throws GuestFault when the code was written for another version of these headers.
void x86_add_module(FunctionTable& table, const X86Module& module);

}  // namespace nue::legacy::x86
