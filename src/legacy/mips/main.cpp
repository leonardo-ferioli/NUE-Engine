// nue_mips_recomp <config.toml>: a program of a MIPS console -> C++. See config/config.hpp for the file, include/nue_legacy/mips/recomp.h for what comes out.
#include "analyse/analysis.hpp"
#include "emit/groups.hpp"
#include "nue_legacy/mips/elf.hpp"

#include <cstdio>
#include <cstring>

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::recomp;

int main(int argc, char** argv) {
    if (argc != 2 || !std::strcmp(argv[1], "--help")) {
        std::printf("nue_mips_recomp <config.toml>\n  translates the program named in the configuration to C++ (src/legacy/mips/README.md)\n");
        return argc == 2 ? 0 : 2;
    }
    std::string error;
    Config config;
    if (!read_config(argv[1], &config, &error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }

    Program program;
    if (!config.program.empty()) {
        if (!Program::load_file(config.program, &program, &error)) { std::fprintf(stderr, "ERROR: unable to load the program: %s\n", error.c_str()); return 1; }
    } else {
        std::FILE* f = std::fopen(config.elf.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "ERROR: unable to load the program: cannot open %s\n", config.elf.c_str()); return 1; }
        std::vector<uint8_t> bytes;
        uint8_t part[65536];
        while (const size_t n = std::fread(part, 1, sizeof part, f)) bytes.insert(bytes.end(), part, part + n);
        std::fclose(f);
        ElfFile elf;
        if (!ElfFile::parse(bytes.data(), bytes.size(), &elf, &error) || !program_from_elf(elf, config.profile, &program, &error)) {
            std::fprintf(stderr, "ERROR: unable to load the program: %s\n", error.c_str());
            return 1;
        }
    }
    if (!suits(config, program, &error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }
    program.imports.insert(program.imports.end(), config.host_functions.begin(), config.host_functions.end());

    Problems problems;
    const Analysis analysis = analyse(program, config, problems);
    if (!config.analysis.empty() && !write_analysis(config.analysis, program, analysis)) {
        std::fprintf(stderr, "ERROR: cannot write %s\n", config.analysis.c_str());
        return 1;
    }
    if (!write_output(program, config, analysis, problems)) { std::fprintf(stderr, "ERROR: cannot write the output in %s\n", config.output.c_str()); return 1; }

    for (const Problem& p : problems.list()) std::fprintf(stderr, "%08X: %s\n", p.address, p.text.c_str());
    std::printf("%s: %zu functions, %zu problems\n", config.name.c_str(), analysis.functions.size(), problems.list().size());
    if (!problems.list().empty() && !config.allow_unresolved) { std::fprintf(stderr, "ERROR: failing because of the problems above\n"); return 1; }
    return 0;
}
