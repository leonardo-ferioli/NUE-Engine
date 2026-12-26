// A guest executable as the recompiler wants it: what the loader of a console found in its file, with no trace of the file's format. The loader's tool writes it to
// a folder (program.txt, readable and comparable, next to image.bin) and nue_arm_recomp reads it from there. A console whose code comes in pieces has one Program for
// each: the two processors of a Nintendo DS and every overlay, the modules of a Switch title, the CROs of a Nintendo 3DS one.
//
// Addresses are 64 bits wide for every processor. In a relocatable program they count from the start of the image. A code address of a 32-bit processor carries the
// state in bit 0 (1: Thumb), as pointers do on the console.
#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::arm {

enum class Isa : uint32_t {
    A64,        // ARMv8-A, 64 bits: Switch
    V4T,        // ARM7TDMI: Game Boy Advance, second processor of the Nintendo DS
    V5TE,       // ARM946E-S: main processor of the Nintendo DS
    V6K,        // ARM11 with VFPv2: Nintendo 3DS
    V8A32,      // ARMv8-A, 32 bits: some Switch titles
};
const char* isa_name(Isa isa);          // "a64", "v4t", "v5te", "v6k", "v8a32": the word in program.txt
inline constexpr uint64_t kNowhere = ~uint64_t(0);

struct Segment {
    std::string name;
    uint64_t address = 0;               // where it is while its code runs
    uint64_t size = 0;                  // in memory; what lies past the bytes is zero
    bool execute = false, write = false;
    std::vector<uint8_t> bytes;         // plain: decompressed, decrypted
    uint64_t stored_at = kNowhere;      // code that the program copies before it runs it (work RAM of a Game Boy Advance, tightly coupled memory of a Nintendo DS):
                                        // where the same bytes are in the image
};
struct Function {                       // a place where a function begins
    uint64_t address = 0;
    uint64_t size = 0;                  // 0: not known, the analysis finds it
    std::string name;                   // "" when the file does not say
    bool guess = false;                 // a pointer that looks like code: dropped without an error when it is not
};
struct Import {
    uint64_t slot = 0;                  // the pointer that the loader fills
    std::string library, name;          // library: "" when the file does not say
    bool data = false;                  // the name of a variable
    bool weak = false;                  // may stay 0
};
struct Pointer { uint64_t at = 0, target = 0; };                    // a word of the image that holds an address of it (relocations)
struct Range { uint64_t address = 0, size = 0; std::string note; }; // data inside code, known to the loader

struct Program {
    std::string name = "game";          // an identifier: the prefix of the generated names
    Isa isa = Isa::A64;
    bool relocatable = false;           // the console decides where it goes: Switch modules, CROs
    uint32_t processor = 0;             // Nintendo DS: 0 the ARM9, 1 the ARM7
    int32_t overlay = -1;               // Nintendo DS: its number; several share addresses
    uint64_t entry = kNowhere;
    uint64_t eh_frame_header = kNowhere;                            // A64: the sorted index of functions and their unwind records
    std::vector<uint8_t> id;            // what the running game's file must have too: the hash or build id its loader gives
    std::vector<Segment> segments;
    std::vector<Function> functions;
    std::vector<Import> imports;
    std::vector<Pointer> pointers;
    std::vector<Range> data;

    const Segment* find(uint64_t address) const;                                 // the segment that holds the address
    std::span<const uint8_t> bytes(uint64_t address, uint64_t count) const;      // empty when they are not all in the file
};

uint64_t code_hash(const Program& program);             // of the executable segments: generated code carries it (A32Module, A64Module)
bool save(const Program& program, const std::filesystem::path& folder, std::string* error = nullptr);
bool load(const std::filesystem::path& folder, Program& program, std::string* error = nullptr);

}  // namespace nue::legacy::arm
