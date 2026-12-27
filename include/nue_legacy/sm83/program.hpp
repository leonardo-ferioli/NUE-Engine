// What nue_sm83_recomp writes about the code it translated: one Program for each ROM, constant data, declared in `<name>.h` as `extern const nue::legacy::sm83::Program <prefix>program;`. The run loop finds a
// function by window, bank and address: the same address is different code in each bank, and the same bank shown at 0000 (MBC1 in its second mode) is different code from the one at 4000.
#pragma once

#include "nue_legacy/sm83/context.hpp"

#include <cstddef>
#include <cstdint>

namespace nue::legacy::sm83 {

inline constexpr uint32_t kProgramVersion = 1;                     // raised when Context or the rules between generated code and the loop change
inline constexpr unsigned kBanks = 512;                            // the largest cartridge: 8 MiB

struct RomIdentity { uint32_t bytes; uint64_t hash; };             // rom_hash of the whole file

// Code that was translated from bytes in work memory, high memory or cartridge memory. It runs only while memory holds those bytes.
struct RamBlock {
    uint16_t address;                                              // of its first byte; 0: it can stand anywhere, and is entered at its first byte only (the routine that starts an object memory transfer)
    uint16_t length;
    const uint8_t* bytes;
    const uint8_t* mask;                                           // 0 where the program changes an operand, which the code then reads when it runs; 0xFF elsewhere
    uint16_t wram_bank;                                            // for D000-DFFF on the Color; 0: any
    Function* function;
    const uint8_t* entries = nullptr;                              // 1 where an instruction begins that the function can be entered at; null: every byte is one. Two blocks can have the same bytes in other instructions
};

struct Program {
    uint32_t version;                                              // kProgramVersion
    uint32_t context_bytes;                                        // sizeof(Context) as the generated code saw it
    RomIdentity rom;
    const uint16_t* const* const* views;                           // [window * kBanks + bank]: 64 pages of 256 addresses, or null; a page: numbers of functions, or null
    Function* const* functions;                                    // functions[0] is null
    const RamBlock* ram_blocks;                                    // by address, the ones that stand anywhere first
    uint32_t ram_block_count;
};

// FNV-1a, 64 bits.
inline uint64_t rom_hash(const uint8_t* bytes, size_t count) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < count; ++i) h = (h ^ bytes[i]) * 0x100000001B3ull;
    return h;
}

// Memory holds the block's bytes at `address` now, apart from the ones it does not care about. Generated code from memory asks again after a write that may have changed it.
bool ram_same(const Context& c, const RamBlock& block, uint16_t address);
Function* lookup_ram(const Context& c);                            // for c.pc >= 0x8000

// The function that can be entered at c.pc with the banks shown now; null: nobody translated it.
inline Function* lookup(const Context& c) {
    if (!c.program) return nullptr;
    const uint16_t pc = c.pc;
    if (pc >= 0x8000) return lookup_ram(c);
    const unsigned window = pc >> 14;
    const uint16_t* const* view = c.program->views[window * kBanks + c.rom_bank[window]];
    const uint16_t* page = view ? view[pc >> 8 & 63] : nullptr;
    return page ? c.program->functions[page[pc & 255]] : nullptr;
}

// The program was made by this version of the recompiler, from this ROM. False with a message.
bool check_program(const Program& program, const uint8_t* rom, size_t bytes, char* message, size_t message_bytes);

}  // namespace nue::legacy::sm83
