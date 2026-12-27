#include "nue_legacy/sm83/program.hpp"

#include <cstdio>

namespace nue::legacy::sm83 {

bool ram_same(const Context& c, const RamBlock& block, uint16_t address) {
    if (block.wram_bank && uint32_t(address) + block.length > 0xD000 && address < 0xE000 && block.wram_bank != c.wram_bank) return false;
    for (uint32_t i = 0; i < block.length; ++i) if ((peek(c, uint16_t(address + i)) ^ block.bytes[i]) & block.mask[i]) return false;
    return true;
}

Function* lookup_ram(const Context& c) {
    const Program& p = *c.program;
    for (uint32_t i = 0; i < p.ram_block_count; ++i) {
        const RamBlock& b = p.ram_blocks[i];
        if (b.address == 0) {
            if (uint32_t(c.pc) + b.length <= 0x10000 && ram_same(c, b, c.pc)) return b.function;
            continue;
        }
        if (b.address > c.pc) break;                               // they are in the order of their addresses
        const unsigned at = unsigned(c.pc) - b.address;
        if (at < b.length && (!b.entries || b.entries[at]) && ram_same(c, b, b.address)) return b.function;
    }
    return nullptr;
}

bool check_program(const Program& program, const uint8_t* rom, size_t bytes, char* message, size_t message_bytes) {
    if (program.version != kProgramVersion || program.context_bytes != sizeof(Context)) {
        std::snprintf(message, message_bytes, "the program was made by another version of nue_sm83_recomp (%u, context of %u bytes; this is %u, %u)", unsigned(program.version), unsigned(program.context_bytes),
                      unsigned(kProgramVersion), unsigned(sizeof(Context)));
        return false;
    }
    const uint64_t hash = rom_hash(rom, bytes);
    if (program.rom.bytes != bytes || program.rom.hash != hash) {
        std::snprintf(message, message_bytes, "this is not the ROM that the program was made from: %016llx, %u bytes; it was %016llx, %u", static_cast<unsigned long long>(hash), unsigned(bytes),
                      static_cast<unsigned long long>(program.rom.hash), unsigned(program.rom.bytes));
        return false;
    }
    return true;
}

}  // namespace nue::legacy::sm83
