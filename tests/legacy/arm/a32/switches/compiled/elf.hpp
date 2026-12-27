// The program that clang and lld made of program.cpp: its bytes as a Program that knows no more than a console's file would, and beside it what the symbols say, which the
// analysis does not get to see.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace compiled_test {

struct Truth {
    struct Function { uint32_t key, size; std::string name; };
    std::vector<Function> functions;
    std::vector<std::pair<uint32_t, char>> marks;                       // sorted: from this address on ARM code (a), Thumb code (t) or data (d), as the ABI has the compiler say
    char at(uint32_t address) const {
        const auto it = std::upper_bound(marks.begin(), marks.end(), address, [](uint32_t a, const std::pair<uint32_t, char>& m) { return a < m.first; });
        return it == marks.begin() ? 'd' : std::prev(it)->second;
    }
};
struct Compiled { nue::legacy::arm::Program program; Truth truth; };

inline nue::legacy::arm::Isa isa_of(const std::string& name) {              // guest.cmake begins the names with the processor
    using nue::legacy::arm::Isa;
    return name.rfind("v4t", 0) == 0 ? Isa::V4T : name.rfind("v5te", 0) == 0 ? Isa::V5TE : Isa::V6K;
}

inline bool read_elf(const std::string& path, Compiled& to, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto give = [&](const char* what) { *error = path + ": " + what; return false; };
    const auto word = [&](size_t at) { uint32_t v = 0; if (at + 4 <= file.size()) std::memcpy(&v, &file[at], 4); return v; };
    const auto half = [&](size_t at) { uint16_t v = 0; if (at + 2 <= file.size()) std::memcpy(&v, &file[at], 2); return uint32_t(v); };
    if (file.size() < 52 || std::memcmp(file.data(), "\x7F" "ELF\x01\x01", 6) != 0) return give("no little-endian ELF file of 32 bits");
    const uint32_t sections = word(32), each = half(46), count = half(48);
    to.program.entry = word(24);
    const auto field = [&](uint32_t section, uint32_t n) { return word(size_t(sections) + size_t(section) * each + n * 4); };       // name type flags address offset size link info
    for (uint32_t s = 0; s < count; ++s) {
        const uint32_t type = field(s, 1), flags = field(s, 2), address = field(s, 3), offset = field(s, 4), size = field(s, 5);
        if ((flags & 2) && size) {                                      // SHF_ALLOC
            nue::legacy::arm::Segment x;
            x.name = flags & 4 ? "code" : type == 8 ? "zero" : "variables";
            x.address = address;
            x.size = size;
            x.execute = flags & 4;
            x.write = flags & 1;
            if (type != 8) {                                            // SHT_NOBITS
                if (size_t(offset) + size > file.size()) return give("cut short");
                x.bytes.assign(file.begin() + std::ptrdiff_t(offset), file.begin() + std::ptrdiff_t(offset) + std::ptrdiff_t(size));
            }
            to.program.segments.push_back(std::move(x));
        }
        if (type != 2) continue;                                        // SHT_SYMTAB
        const uint32_t names = field(field(s, 6), 4);
        for (uint32_t n = 0; n < size / 16; ++n) {
            const size_t at = size_t(offset) + n * 16;
            const uint32_t value = word(at + 4), kind = file[at + 12] & 15;
            const size_t from = size_t(names) + word(at);
            const std::string name = from < file.size() ? std::string(reinterpret_cast<const char*>(&file[from])) : std::string();
            if (kind == 2) to.truth.functions.push_back({value, word(at + 8), name});
            else if (name.size() >= 2 && name[0] == '$' && (name[1] == 'a' || name[1] == 't' || name[1] == 'd')) to.truth.marks.push_back({value & ~1u, name[1]});
        }
    }
    std::stable_sort(to.truth.marks.begin(), to.truth.marks.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return !to.program.segments.empty() || give("nothing in it");
}

}  // namespace compiled_test
