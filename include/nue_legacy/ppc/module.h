// What the recompiler writes about an image, for the bridge that puts it in memory: one `extern const PPCModule <name>_module;` per program description.
#pragma once
#include "nue_legacy/ppc/context.h"

namespace nue::legacy::ppc {

inline constexpr uint32_t kPpcCodeVersion = 1;      // grows when code of an older recompiler no longer fits these headers
inline constexpr uint32_t kPpcAbsolute = 0xFFFFFFFFu;

enum class Cpu : uint32_t { Cell, Gekko, Broadway, Espresso };

struct PPCFuncMapping {
    uint32_t guest;                 // address; in a relocatable module, offset inside its section
    uint32_t section;               // kPpcAbsolute, or a section of the relocatable module
    PPCAnyFunction host;
};

struct PPCModule {
    uint32_t version;               // kPpcCodeVersion
    Cpu cpu;
    const char* name;
    uint64_t code_hash;             // of the executable sections the code was made from (code_hash() in program.hpp): the bridge compares it with what it loaded
    const PPCFuncMapping* functions;
    uint32_t function_count;
    // Relocatable modules (REL): the generated code adds these to its offsets. The bridge writes them when the game has linked the module, before its first call.
    uint32_t* section_bases;        // null: the image has fixed addresses
    uint32_t section_count;
};

// Registers every function of an image. For a relocatable module, section_bases must be filled.
void ppc_add_module(PPCFunctionTable& table, const PPCModule& module);
void ppc_remove_module(PPCFunctionTable& table, const PPCModule& module);

}  // namespace nue::legacy::ppc
