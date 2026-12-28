// Writes the programs of path_programs.hpp as a port would have collected them, for test_paths.cpp.
#include "path_programs.hpp"

#include "nue_legacy/ps2/vu/reach.hpp"
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include <cstdio>

using namespace vu_test;
namespace vu_recomp = nue::legacy::ps2::vu_recomp;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = argv[1], programs = folder + "/programs";
    for (PathProgram p : path_programs()) {
        const uint32_t size = p.unit ? 0x4000 : 0x1000;
        std::vector<uint8_t> code(size);
        const std::vector<uint32_t>& words = p.program.words();
        for (size_t n = 0; n < words.size(); ++n) std::memcpy(code.data() + ((p.at + 4 * n) & (size - 1)), &words[n], 4);
        const nue::legacy::ps2::vu::Reach reach = nue::legacy::ps2::vu::reachable(code, p.at);
        vu_recomp::ProgramCode first;
        first.unit = p.unit;
        first.start = p.at;
        first.begin = p.goes_on ? p.at : reach.begin;
        const uint32_t bytes = p.goes_on ? p.program.bytes() : reach.bytes;
        first.code.assign(code.begin() + first.begin, code.begin() + first.begin + bytes);
        first.name = vu_recomp::program_name(first.unit, first.start, first.begin, first.code);
        std::vector<vu_recomp::ProgramCode> all = {first};
        if (p.goes_on) vu_recomp::add_continuations(all);
        for (const vu_recomp::ProgramCode& c : all) if (!vu_recomp::write_program(programs, c.unit, c.start, c.begin, c.code)) return 1;
        if (p.targets.empty()) continue;
        std::FILE* const f = std::fopen((programs + "/" + first.name + ".targets").c_str(), "wb");
        if (!f) return 1;
        for (const uint32_t target : p.targets) std::fprintf(f, "%04x\n", target);
        std::fclose(f);
    }
    std::FILE* const f = std::fopen((folder + "/vu_paths.toml").c_str(), "wb");
    if (!f) return 1;
    std::fprintf(f, "[main]\nname = \"vu_paths\"\nprefix = \"\"\noutput = \"generated\"\nprograms = \"programs\"\n");
    std::fclose(f);
    return 0;
}
