// The programs of trace_guests.hpp as nue_sm83_recomp gets them the first time, when nobody knows yet what they do in memory; and the cartridge of trace_each.hpp, with its two blocks in the configuration.
#include "asm/assembler.hpp"
#include "trace_each.hpp"
#include "trace_guests.hpp"

#include <algorithm>

using namespace nue::legacy::sm83::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    bool good = true;
    for (const MemoryGuest& g : kMemoryGuests) {
        const std::string name = "sm83_ram_" + std::string(g.name);
        const std::vector<uint8_t> rom = make_rom(g.source, 4);
        good = good && write_bytes(folder + name + ".gb", rom) && write_text(folder + name + ".toml", configuration(name, rom) + "allow_unresolved = true\n");
    }

    const EachInMemory each = each_in_memory();
    std::vector<uint8_t> rom(0x8000, 0xC9);
    rom[0x0100] = 0x18;                                            // JR to itself: the test puts the processor where it wants it
    rom[0x0101] = 0xFE;
    std::copy(each.bytes.begin(), each.bytes.end(), rom.begin() + 0x4000);
    char text[160];
    std::snprintf(text, sizeof text, "allow_unresolved = true\n\n[[ram_code]]\naddress = 0x%04X\nsize = %zu\nrom_bank = 1\nrom_address = 0x4000\nchanges = [", kChanging, each.bytes.size());
    std::string toml = configuration("sm83_ram_each", rom) + text;
    for (uint16_t at : each.operands) toml += std::to_string(at) + ", ";
    std::snprintf(text, sizeof text, "]\n\n[[ram_code]]\naddress = 0x%04X\nsize = %zu\nrom_bank = 1\nrom_address = 0x4000\n", kFixed, each.bytes.size());
    good = good && write_bytes(folder + "sm83_ram_each.gb", rom) && write_text(folder + "sm83_ram_each.toml", toml + text);
    if (!good) std::printf("cannot write in %s\n", folder.c_str());
    return good ? 0 : 1;
}
