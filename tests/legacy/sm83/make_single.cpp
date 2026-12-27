// The cartridge of emit_single.hpp, every instruction of it named in the configuration.
#include "emit_single.hpp"

using namespace nue::legacy::sm83::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string stem = std::string(argv[1]) + "/sm83_single";
    const SingleCartridge s = single_cartridge();
    std::string toml = configuration("sm83_single", s.rom);
    for (const Case& c : s.cases) toml += entry(1, c.address);
    return write_bytes(stem + ".gb", s.rom) && write_text(stem + ".toml", toml) ? 0 : 1;
}
