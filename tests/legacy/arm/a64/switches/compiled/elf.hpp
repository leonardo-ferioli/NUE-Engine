// The program that clang and lld made of program.cpp: its bytes as a Program that knows no more than the file of a console would, and beside it what the symbols say, which
// the analysis does not get to see.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace a64_test {

struct Truth {
    struct Function { uint32_t offset, size; std::string name; };
    std::vector<Function> functions;                                    // sorted
    std::vector<std::pair<uint32_t, char>> marks;                       // sorted: from this offset on code (x) or data (d), as the ABI has the compiler say
    bool code(uint32_t offset) const {
        const auto it = std::upper_bound(marks.begin(), marks.end(), offset, [](uint32_t a, const std::pair<uint32_t, char>& m) { return a < m.first; });
        return it != marks.begin() && std::prev(it)->second == 'x';
    }
    const Function* function(uint32_t offset) const {
        for (const Function& f : functions) if (offset >= f.offset && offset - f.offset < f.size) return &f;
        return nullptr;
    }
};
struct Compiled { nue::legacy::arm::Program program; Truth truth; };

inline bool read_elf(const std::string& path, Compiled& to, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto give = [&](const char* what) { *error = path + ": " + what; return false; };
    const auto number = [&](uint64_t at, uint32_t bytes) { uint64_t v = 0; if (at <= file.size() && bytes <= file.size() - at) std::memcpy(&v, file.data() + at, bytes); return v; };
    const auto text = [&](uint64_t at) { std::string s; for (; at < file.size() && file[at]; ++at) s += char(file[at]); return s; };
    if (file.size() < 64 || std::memcmp(file.data(), "\x7F" "ELF\x02\x01", 6) != 0) return give("no little-endian ELF file of 64 bits");
    nue::legacy::arm::Program& p = to.program;
    p.isa = nue::legacy::arm::Isa::A64;
    p.relocatable = true;
    p.entry = number(24, 8);
    p.id = {1, 2, 3, 4};
    for (uint64_t k = 0, at = number(32, 8); k < number(56, 2); ++k, at += number(54, 2)) {                     // what is loaded
        if (number(at, 4) != 1 || !number(at + 40, 8)) continue;
        const uint64_t offset = number(at + 8, 8), size = number(at + 32, 8);
        if (offset > file.size() || size > file.size() - offset) return give("cut short");
        nue::legacy::arm::Segment s;
        s.execute = number(at + 4, 4) & 1;
        s.write = number(at + 4, 4) & 2;
        s.name = s.execute ? ".text" : s.write ? ".data" : ".rodata";
        s.address = number(at + 16, 8);
        s.size = number(at + 40, 8);
        s.bytes.assign(file.begin() + std::ptrdiff_t(offset), file.begin() + std::ptrdiff_t(offset + size));
        p.segments.push_back(std::move(s));
    }
    const uint64_t sections = number(40, 8), each = number(58, 2), count = number(60, 2), names = number(sections + number(62, 2) * each + 24, 8);
    for (uint64_t n = 0; n < count; ++n) {
        const uint64_t s = sections + n * each, type = number(s + 4, 4), offset = number(s + 24, 8), size = number(s + 32, 8);
        if (text(names + number(s, 4)) == ".eh_frame_hdr") p.eh_frame_header = number(s + 16, 8);
        if (type == 4) for (uint64_t at = offset; at < offset + size; at += 24) {                                // SHT_RELA
            if (number(at + 8, 4) != 1027) return give("a relocation that is not R_AARCH64_RELATIVE");
            p.pointers.push_back({number(at, 8), number(at + 16, 8)});
        }
        if (type != 2) continue;                                        // SHT_SYMTAB
        const uint64_t strings = number(sections + number(s + 40, 4) * each + 24, 8);
        for (uint64_t at = offset; at < offset + size; at += 24) {
            const std::string name = text(strings + number(at, 4));
            const uint32_t value = uint32_t(number(at + 8, 8));
            if ((file[at + 4] & 15) == 2) to.truth.functions.push_back({value, uint32_t(number(at + 16, 8)), name});
            else if (name.size() >= 2 && name[0] == '$' && (name[1] == 'x' || name[1] == 'd')) to.truth.marks.push_back({value, name[1]});
        }
    }
    std::stable_sort(to.truth.marks.begin(), to.truth.marks.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::sort(to.truth.functions.begin(), to.truth.functions.end(), [](const auto& a, const auto& b) { return a.offset < b.offset; });
    return !p.segments.empty() || give("nothing in it");
}

}  // namespace a64_test
