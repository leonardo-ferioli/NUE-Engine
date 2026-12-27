// Symbol files as RGBDS, WLA DX and the emulators write them: one "BB:AAAA Name" in a line, hexadecimal, comments after ";". What is not at 0000 to 7FFF is memory and no concern of the tool.
#include "config/config.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace nue::legacy::sm83::recomp {

bool read_symbols(const std::string& path, std::vector<Entry>* out) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        line.resize(std::min(line.size(), line.find(';')));
        unsigned bank = 0, address = 0;
        char name[200] = "";
        if (std::sscanf(line.c_str(), "%x:%x %199s", &bank, &address, name) != 3 || address > 0x7FFF || bank > 0xFFFF) continue;
        out->push_back({at(uint16_t(bank), uint16_t(address)), name, EntryFrom::symbol});
    }
    return true;
}

}  // namespace nue::legacy::sm83::recomp
