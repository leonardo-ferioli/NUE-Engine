// A small reader of 32-bit Windows programs, for this test: sections and the entry point, as nue_x86_recomp takes them.
//
//   nue_x86_c_unpack <program.exe> <folder>
//
// Only what lld-link writes with /fixed and without imports: anything else is refused.
#include "nue_legacy/x86/program.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
int fail(const char* why) { std::fprintf(stderr, "nue_x86_c_unpack: %s\n", why); return 1; }
}

int main(int argc, char** argv) {
    if (argc != 3) return fail("<program.exe> <folder>");
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto word = [&](size_t at, unsigned bytes = 4) {
        uint32_t v = 0;
        for (unsigned n = 0; n < bytes && at + n < file.size(); ++n) v |= uint32_t(file[at + n]) << 8 * n;
        return v;
    };
    const size_t pe = word(0x3C);
    if (word(0, 2) != 0x5A4D || word(pe) != 0x4550 || word(pe + 4, 2) != 0x014C || word(pe + 24, 2) != 0x010B) return fail("not a 32-bit x86 program");
    const uint32_t base = word(pe + 24 + 28), directories = word(pe + 24 + 92);
    if (directories > 1 && word(pe + 24 + 96 + 8)) return fail("it imports something");
    nue::legacy::x86::Program p;
    p.name = "guest";
    p.entry = base + word(pe + 24 + 16);
    const uint32_t count = word(pe + 6, 2);
    size_t at = pe + 24 + word(pe + 20, 2);
    for (uint32_t n = 0; n < count; ++n, at += 40) {
        nue::legacy::x86::Section s;
        char name[9] = {};
        if (at + 40 > file.size()) return fail("cut off");
        std::memcpy(name, &file[at], 8);
        const uint32_t size = word(at + 8), raw = word(at + 16), offset = word(at + 20), kind = word(at + 36);
        s.name = name;
        s.address = base + word(at + 12);
        s.size = size;
        s.execute = kind & 0x20000000;
        s.write = kind & 0x80000000;
        const uint32_t bytes = raw < size ? raw : size;
        if (uint64_t(offset) + bytes > file.size()) return fail("cut off");
        s.bytes.assign(file.begin() + offset, file.begin() + offset + bytes);
        p.sections.push_back(std::move(s));
    }
    std::string error;
    if (!nue::legacy::x86::save(p, argv[2], &error)) return fail(error.c_str());
    return 0;
}
