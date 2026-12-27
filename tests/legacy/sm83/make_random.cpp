// The cartridge of emit_random.hpp.
#include "emit_random.hpp"

using namespace nue::legacy::sm83::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string stem = std::string(argv[1]) + "/sm83_random";
    const RandomCartridge r;
    std::string toml = configuration("sm83_random", r.rom());
    for (unsigned bank = 1; bank <= RandomCartridge::kCodeBanks; ++bank) toml += entry(bank, 0x4000);
    return write_bytes(stem + ".gb", r.rom()) && write_text(stem + ".toml", toml) ? 0 : 1;
}
