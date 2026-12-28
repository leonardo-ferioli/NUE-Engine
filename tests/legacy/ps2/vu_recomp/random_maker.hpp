// What make_random.cpp and make_random_tight.cpp share: the random programs, each written with the bytes that VectorUnit::met would give for it.
#pragma once

#include "random_programs.hpp"

#include "nue_legacy/ps2/vu/reach.hpp"
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include <cstdio>
#include <string>

namespace vu_test {

inline int make_random(int argc, char** argv, const char* name, unsigned files, const char* more) {
    if (argc != 2) return 2;
    const std::string folder = argv[1];
    for (uint32_t seed = 1; seed <= kRandomPrograms; ++seed) {
        const unsigned unit = random_unit(seed);
        RandomProgram random(seed, unit);
        std::vector<uint8_t> code(unit ? 0x4000 : 0x1000);
        const std::vector<uint32_t>& words = random.program().words();
        if (random.at() + words.size() * 4 > code.size()) return 1;
        std::memcpy(code.data() + random.at(), words.data(), words.size() * 4);
        const vu::Reach reach = vu::reachable(code, random.at());
        if (!nue::legacy::ps2::vu_recomp::write_program(folder + "/programs", unit, random.at(), reach.begin, std::span<const uint8_t>(code).subspan(reach.begin, reach.bytes))) return 1;
    }
    std::FILE* const f = std::fopen((folder + "/" + name + ".toml").c_str(), "wb");
    if (!f) return 1;
    std::fprintf(f, "[main]\nname = \"%s\"\noutput = \"generated\"\nprograms = \"programs\"\nfiles = %u\n%s", name, files, more);
    std::fclose(f);
    return 0;
}

}  // namespace vu_test
