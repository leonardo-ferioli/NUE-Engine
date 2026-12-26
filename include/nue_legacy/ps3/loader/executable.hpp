// PlayStation 3 executables: the PPU ELF, the debug SELF around it, PRX modules. Used by the console's tool, which writes a ppc::Program for the recompiler, and by
// the running game. An encrypted SELF is refused: NUE has no keys, the project brings decrypted files.
#pragma once
#include "nue_legacy/ppc/program.hpp"

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::ps3 {

struct Segment { uint32_t address = 0, memory_size = 0; bool execute = false, write = false; std::vector<uint8_t> bytes; };
struct Tls { uint32_t address = 0, file_size = 0, memory_size = 0; bool present = false; };
struct ProcessParameters { uint32_t sdk_version = 0x00360001, priority = 1001, stack_size = 0x10000, malloc_page_size = 0x100000, ppc_seg = 0; };
struct ImportedFunction { uint32_t id, slot, stub; };           // the hash of its name; the word that must hold a descriptor's address; the code that calls it
struct ReferenceList { uint32_t id, list; };                    // entries of { type, address, addend } to patch with the address of what `id` names
struct ImportedLibrary { std::string name; std::vector<ImportedFunction> functions; std::vector<ReferenceList> variables, function_references; };
struct ExportedLibrary { std::string name; uint16_t attributes = 0; std::map<uint32_t, uint32_t> functions, variables; };      // id -> address of the descriptor, or of the variable

struct Executable {
    bool module = false;                        // a PRX
    std::string name;                           // of the module
    std::vector<Segment> segments;              // at the addresses they run at
    uint32_t entry = 0;                         // the address of the entry's descriptor; 0 for a module
    uint32_t toc = 0;
    Tls tls;
    ProcessParameters parameters;
    std::vector<ImportedLibrary> imports;
    std::vector<ExportedLibrary> exports;       // the one with attribute 0x8000 holds start 0xBC9A0086, stop 0xAB779874
    std::vector<uint32_t> descriptors;          // addresses of { code, toc } pairs found in the data
    std::vector<uint32_t> relocated_code;       // places inside segments that hold the address of code (modules only)
};
struct LoadOptions { std::vector<uint32_t> segment_bases; };    // a module's: where the project puts its segments, multiples of 64 KiB
bool parse(std::span<const uint8_t> file, const LoadOptions& options, Executable& out, std::string* error);        // ELF or debug SELF
bool unwrap_self(std::span<const uint8_t> file, std::vector<uint8_t>& elf, std::string* error);

ppc::Program make_program(const Executable& executable, std::string name);         // stubs are imports, so they are not translated

uint32_t function_id(std::string_view name);                                       // the hash the console's linker makes of a name

struct SpuFile { uint32_t address; uint32_t size; std::string name; };              // SPU programs inside the image, by their ELF headers
std::vector<SpuFile> find_spu_programs(const Executable& executable);

struct ParamSfo { std::map<std::string, std::string> text; std::map<std::string, uint32_t> numbers; };
bool parse_sfo(std::span<const uint8_t> file, ParamSfo& out, std::string* error);

}  // namespace nue::legacy::ps3
