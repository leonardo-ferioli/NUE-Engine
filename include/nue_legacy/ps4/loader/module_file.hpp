// A PlayStation 4 executable or shared object, read: what is in the file, checked, with nothing placed in memory yet. Knows no guest, no thread and no library: it needs
// nue::nue only, and a tool can use it too.
//
//   ModuleFile file;
//   if (!parse_module({bytes, size}, "eboot.bin", file, error)) ...            an encrypted file, a damaged one, one of another machine: `error` says which
//   const uint64_t address = <file.extent bytes, 16 KiB aligned>;
//   copy_image({bytes, size}, file, address);                                  segments in place, the rest zero
//   relocate(file, {address, tls module, tls offset}, resolver, error);        linker.hpp
#pragma once
#include "nue_legacy/ps4/loader/elf.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps4::loader {

struct Segment { SegmentType type; uint32_t flags; uint64_t file_offset /* in the ELF */, vaddr, file_bytes, memory_bytes, alignment; };
struct NamedId { std::string name; uint16_t id = 0, version = 0, attributes = 0; };      // a module or a library of the dynamic table
struct Symbol {
    std::string nid;                     // the 11 characters before the first '#'; a whole name for the few that have none (module_start)
    std::string library, module;         // names, from the ids after it; empty for a symbol of this image without them
    uint64_t value = 0, size = 0;        // value: a virtual address of this image; meaningless for an import
    uint8_t type = 0, binding = 0;       // 1 object, 2 function, 6 thread-local; 0 local, 1 global, 2 weak
    bool defined = false;                // false: an import
};
struct Relocation { uint64_t offset = 0; uint32_t type = 0, symbol = 0; int64_t addend = 0; };       // symbol: index in ModuleFile::symbols

struct ModuleFile {
    std::string path;
    FileType type = kTypeDynamic;
    bool program() const { return type != kTypeDynamic; }
    bool fixed() const { return type == kTypeExec || type == kTypeReplayExec; }          // must be placed where it was linked
    uint64_t entry = 0;                  // virtual addresses, here and below: relative to nothing. An address in memory is `vaddr - lowest + base`
    uint64_t lowest = 0, extent = 0;     // of the loadable segments, in whole pages of 16 KiB
    std::vector<Segment> segments;       // every program header, in the order of the file
    std::string name;                    // the module's own, from kTagModuleInfo: "libc"
    uint16_t version = 0;
    std::vector<std::string> needed;     // file names: "libkernel.prx"
    std::vector<NamedId> modules, libraries, exported_libraries;                          // imported ones first
    std::vector<Symbol> symbols;         // [0] is the null symbol
    std::vector<Relocation> relocations; // the general ones, then the jump slots
    uint64_t init = 0, fini = 0;         // 0: none
    uint64_t init_array = 0, init_array_bytes = 0, fini_array = 0, fini_array_bytes = 0, preinit_array = 0, preinit_array_bytes = 0;
    uint64_t tls = 0, tls_file_bytes = 0, tls_memory_bytes = 0, tls_alignment = 0;        // memory_bytes 0: no thread-local storage
    uint64_t process_param = 0, module_param = 0;
    uint64_t eh_frame_header = 0, eh_frame_header_bytes = 0;
    uint8_t fingerprint[20] = {};
};

// False with `error`: never crashes and never reads outside `file`, whatever is in it. Nothing is decrypted: an encrypted or compressed segment is refused by name.
bool parse_module(std::span<const uint8_t> file, const char* path, ModuleFile& out, std::string& error);

// Where byte `elf_offset` of the ELF is in the file: the same place, or inside the SELF segment that has it. ~0: nowhere.
uint64_t file_position(std::span<const uint8_t> file, uint64_t elf_offset);

// Writes the loadable segments at `base` (memory of `extent` bytes that can be written) and zeros where the file has nothing. False: the file is shorter than it says.
bool copy_image(std::span<const uint8_t> file, const ModuleFile& module, uint64_t base);

}  // namespace nue::legacy::ps4::loader
