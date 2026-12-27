// Wii U executables: RPX (the program) and RPL (its own libraries), relocatable ELF files with compressed sections, imports and exports by name. Used by the console's
// tool, which writes a ppc::Program for the recompiler, and by the running game: both place everything at the same addresses.
#pragma once
#include "nue_legacy/ppc/program.hpp"

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::wiiu {

enum : uint32_t {                               // where things go. 0x0FF00000 to 0x10000000 is the unused top of the console's code area
    kText = 0x02000000, kDataImports = 0x0FF00000, kHostFunctions = 0x0FF80000, kData = 0x10000000, kLoadArea = 0xC0000000,
};
struct FileInfo {                               // the last section of the file, 0x60 bytes
    uint32_t version = 0, text_size = 0, text_align = 0, data_size = 0, data_align = 0, sda_base = 0, sda2_base = 0, stack_size = 0, heap_size = 0, flags = 0, min_version = 0, sdk_version = 0,
             sdk_revision = 0;
    int16_t tls_module = -1;
    uint16_t tls_align_shift = 0;
};
struct ImportedSymbol { std::string library, name; bool data = false; uint32_t address = 0; };       // functions: their slot at 0xC0xxxxxx. Data: the object the layer makes for it
struct ExportedSymbol { std::string name; bool data = false, tls = false; uint32_t address = 0; };
struct Relocation { uint32_t at = 0, type = 0, target = 0; };           // applied already; REL24 to imports are not, because they do not reach
struct Module {
    std::string name;                           // file name without its ending
    bool library = false;
    FileInfo info;
    uint32_t entry = 0;
    std::vector<ppc::Section> sections;         // placed and relocated: code, data, .bss
    std::vector<ImportedSymbol> imports;
    std::vector<ExportedSymbol> exports;
    std::vector<ppc::FunctionSeed> functions;   // from the symbol table, when it has any
    std::vector<Relocation> relocations;        // into code and data: every place that holds or makes a code address
    uint32_t tls_begin = 0, tls_size = 0;       // the template of thread-local data
    uint32_t end_of_data = 0;                   // the game's heap begins after it
};
struct PlaceOptions { uint32_t text = 0, data = 0; uint32_t data_imports = kDataImports; };          // 0: the addresses in the file. For libraries: after the ones before them
bool parse(std::span<const uint8_t> file, const PlaceOptions& options, Module& out, std::string* error);
ppc::Program make_program(const Module& module, std::string name);
bool inflate(std::span<const uint8_t> zlib, std::span<uint8_t> out);     // exactly out.size() bytes

struct TitleInfo { std::string rpx; std::vector<std::string> arguments; uint64_t title_id = 0; uint32_t max_size = 0, max_codesize = 0, stack_sizes[3] = {}, sdk_version = 0; };
bool parse_title(std::string_view cos_xml, std::string_view app_xml, TitleInfo& out, std::string* error);

}  // namespace nue::legacy::wiiu
