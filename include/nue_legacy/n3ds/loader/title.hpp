// Nintendo 3DS titles: NCSD (.3ds, .cci), CIA, NCCH (.cxi, .app, .cfa), 3DSX and ELF; the parts of a title; RomFS; CRO modules. Decrypted images only: NUE has no keys, and
// an encrypted file is refused with a sentence that says how to dump it.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace nue::legacy::n3ds {

// Reads `bytes` at `offset`; false past the end. Titles are gigabytes: a reader takes them from the VFS piece by piece.
using Reader = std::function<bool(uint64_t offset, std::span<uint8_t> bytes)>;
Reader memory_reader(std::span<const uint8_t> bytes);                                       // the bytes stay where they are

struct CodeSegment { uint32_t address = 0, bytes = 0, pages = 0; };
struct ExtendedHeader {
    std::string name;
    bool compressed = false;
    CodeSegment text, rodata, data;
    uint32_t bss = 0, stack = 0;
    uint64_t program_id = 0, save_size = 0;
    uint8_t priority = 0x30;
    int8_t ideal_processor = 0;
    uint8_t system_mode = 0, new_system_mode = 0;                                           // how much memory the application has
    bool fast_processor = false, l2_cache = false;
    uint32_t kernel_version = 0;                // 0: not said. From 0x022C on the linear heap is at 0x30000000
    std::vector<std::string> services;
};
struct File { std::string path; uint64_t offset = 0, bytes = 0; };                          // of a RomFS: "/a/b.bin"
class RomFs {
public:
    static std::shared_ptr<RomFs> open(Reader reader, std::string* error);                  // an IVFC image or a level 3 alone
    virtual ~RomFs() = default;
    virtual const std::vector<File>& files() const = 0;
    virtual const std::vector<std::string>& directories() const = 0;
    virtual uint64_t image_bytes() const = 0;                                               // the level 3 image, which titles read and parse themselves
    virtual bool read_image(uint64_t offset, std::span<uint8_t> bytes) const = 0;
};

struct Title {
    uint64_t program_id = 0;
    std::string product_code;
    ExtendedHeader header;
    std::vector<uint8_t> code;                  // .code, decompressed: text, rodata, data one after the other, each filled up to a page
    std::vector<uint8_t> icon, banner;          // as they are in the ExeFS
    std::shared_ptr<RomFs> romfs;               // null: none
    std::array<uint8_t, 32> code_sha256{};      // Program::id
    bool homebrew = false;                      // 3DSX, ELF: relocated for 0x00100000
};
std::optional<Title> read_title(Reader file, uint64_t bytes, std::string* error);
std::optional<std::vector<uint8_t>> decompress_blz(std::span<const uint8_t> bytes, std::string* error);              // nue_legacy/handheld does it

// A module that a title loads itself, or the description of the exports of its executable (static.crs).
struct Cro {
    std::string name;
    std::vector<uint8_t> bytes;
    struct Segment { uint32_t offset = 0, bytes = 0, kind = 0; };                           // kind: 0 code, 1 rodata, 2 data, 3 bss
    std::vector<Segment> segments;
    struct Export { std::string name; uint32_t tag = 0; };                                  // tag: segment in the low 4 bits, offset above
    std::vector<Export> named;
    std::vector<uint32_t> indexed;
    struct Relocation { uint32_t target_tag = 0; uint8_t type = 0, segment = 0; uint32_t addend = 0; };
    std::vector<Relocation> internal;
    uint32_t on_load = 0xFFFFFFFF, on_exit = 0xFFFFFFFF, on_unresolved = 0xFFFFFFFF;        // tags
};
std::optional<Cro> read_cro(std::span<const uint8_t> bytes, std::string* error);

// For the recompiler: the title, and one relocatable program for each CRO in its RomFS ("<name>_<module>").
arm::Program to_program(const Title& title, const std::string& name);
arm::Program to_program(const Cro& module, const std::string& name);

}  // namespace nue::legacy::n3ds
