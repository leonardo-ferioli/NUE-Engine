// PSP executables: PBP packages, PARAM.SFO, and the PRX, a relocatable ELF with Sony's module information, imports, exports and two relocation formats. Encrypted files are recognised and named, not
// opened: no keys are here.
#pragma once

#include "nue_legacy/mips/elf.hpp"

#include <map>
#include <span>

namespace nue::legacy::psp {

struct PrxImport { std::string library; uint32_t nid = 0, stub = 0; };                        // `stub`: address in the loaded module
struct PrxVariableImport { std::string library; uint32_t nid = 0, references = 0; };
struct PrxExport { std::string library; uint32_t nid = 0, address = 0; bool variable = false; };  // library "": the module's own entry points
struct Prx {
    std::string name;
    uint16_t attributes = 0;
    uint8_t version[2] = {};
    bool relocatable = false;
    uint32_t base = 0;                                        // where it was placed
    uint32_t entry = 0, gp = 0;                               // absolute; entry from the header, or module_start's export when that is 0
    uint32_t stop = 0;                                        // module_stop, or 0
    uint32_t thread_priority = 32, thread_stack = 0x40000, thread_attributes = 0x80000000, sdk_version = 0;
    std::vector<mips::ElfSegment> segments;                    // vaddr made absolute
    std::vector<PrxImport> imports;
    std::vector<PrxVariableImport> variables;
    std::vector<PrxExport> exports;
    std::vector<mips::ProgramRelocation> relocations;          // section = segment index; every place the loader changed: the recompiler finds functions and jump tables with them
};

enum class FileKind : uint8_t { unknown, elf, prx, pbp, encrypted, compressed, iso };
FileKind identify(std::span<const uint8_t> file);
// "module name, tag 0x........" of an encrypted executable, for the message that says to decrypt it first.
std::string describe_encrypted(std::span<const uint8_t> file);

// Places the module at `base` (ignored for one linked at a fixed address) in `memory`, which is the guest's memory from address `memory_begin` on: segments, zeros, relocations. False with a message.
bool load_prx(std::span<const uint8_t> file, uint32_t base, std::span<uint8_t> memory, uint32_t memory_begin, Prx* out, std::string* error);
// For the recompiler: the module placed at `base` by itself.
bool program_from_prx(std::span<const uint8_t> file, uint32_t base, mips::Program* out, std::string* error);

struct Pbp { std::span<const uint8_t> part[8]; };             // PARAM.SFO, ICON0.PNG, ICON1.PMF, PIC0.PNG, PIC1.PNG, SND0.AT3, DATA.PSP, DATA.PSAR; empty when absent
bool parse_pbp(std::span<const uint8_t> file, Pbp* out, std::string* error);

struct SfoValue { bool is_text = false; std::string text; uint32_t number = 0; uint32_t max_size = 0; };
using Sfo = std::map<std::string, SfoValue>;
bool parse_sfo(std::span<const uint8_t> file, Sfo* out, std::string* error);
std::vector<uint8_t> write_sfo(const Sfo& sfo);

// The NID of a function name.
uint32_t nid_of(const std::string& name);

}  // namespace nue::legacy::psp
