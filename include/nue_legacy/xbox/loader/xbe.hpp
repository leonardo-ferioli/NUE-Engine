// The console's executable, XBE. Read by the tool that prepares it for the recompiler and by the running game, from the same bytes.
#pragma once
#include "nue_legacy/x86/program.hpp"
#include "nue_legacy/xbox/kernel_types.hpp"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::xbox::loader {

enum class XbeKeys : uint8_t { Retail, Debug, Beta, Chihiro };      // which constants hide the entry point and the import table
enum SectionFlags : uint32_t { kSectionWritable = 1, kSectionPreload = 2, kSectionExecutable = 4, kSectionInserted = 8, kSectionHeadReadOnly = 16, kSectionTailReadOnly = 32 };

struct XbeSection {
    std::string name;
    uint32_t header = 0;                                            // guest address of its header, which the kernel and the game know it by
    uint32_t flags = 0, address = 0, size = 0;                      // in memory
    uint32_t file_offset = 0, file_size = 0;
    uint32_t head_count = 0, tail_count = 0;                        // guest addresses of the counters it shares with its neighbours' pages
};
struct XbeLibrary { std::string name; uint16_t major = 0, minor = 0, build = 0, flags = 0; };       // SDK libraries linked into the game
struct XbeCertificate { uint32_t title_id = 0, allowed_media = 0, region = 0, ratings = 0, disc = 0, version = 0; std::string title_name; };

struct Xbe {
    XbeKeys keys = XbeKeys::Retail;
    uint32_t base = 0, image_size = 0, headers_size = 0;
    uint32_t entry = 0, imports_address = 0;                        // decoded
    uint32_t init_flags = 0, stack_size = 0, heap_reserve = 0, heap_commit = 0, tls_directory = 0, certificate_address = 0;
    XbeCertificate certificate;
    std::vector<XbeSection> sections;
    std::vector<XbeLibrary> libraries;
    std::vector<uint32_t> imports;                                  // ordinals, in the order of the table
};

// Everything is checked: a file that lies about an offset gives an error, never a read outside `file`.
bool parse(std::span<const uint8_t> file, Xbe& out, std::string* error = nullptr);
// For nue_x86_recomp: every executable section with its bytes, the others too (jump tables, vtables), and the import slots. `name` prefixes the generated functions.
x86::Program to_program(std::span<const uint8_t> file, const Xbe& xbe, const std::string& name);

// ---- in the memory of the running console
struct Target {
    uint8_t* base = nullptr;                                        // host address of guest address 0
    std::function<bool(uint32_t address, uint32_t bytes)> map;      // makes whole pages usable, zeroed. False: no memory
    std::function<uint32_t(uint32_t ordinal)> resolve;              // the address of a kernel export
};
class Image {
public:
    // Puts headers and preloaded sections in memory and fills the import table. `file` must stay alive: sections load later from it.
    static bool load(std::span<const uint8_t> file, const Target& target, Image& out, std::string* error = nullptr);
    const Xbe& xbe() const { return xbe_; }
    // Of the bytes of the executable sections in the file, as code_hash() of the program: equal to X86Module::code_hash when the code was made from this file.
    uint64_t code_hash() const;
    // XeLoadSection and XeUnloadSection, by the guest address of the section's header: they count, and the first load copies the bytes.
    NtStatus load_section(uint32_t header);
    NtStatus unload_section(uint32_t header);

private:
    const XbeSection* find(uint32_t header) const;
    void copy(const XbeSection& s) const;
    Xbe xbe_;
    std::span<const uint8_t> file_;
    uint8_t* base_ = nullptr;
};

}  // namespace nue::legacy::xbox::loader
