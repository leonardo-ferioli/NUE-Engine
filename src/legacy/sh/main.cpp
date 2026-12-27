// nue_sh_recomp <config.toml>: a program of the Dreamcast or the Saturn -> C++. See config/config.hpp for the file, include/nue_legacy/sh/recomp.h for what comes out.
#include "analyse/modes.hpp"
#include "emit/groups.hpp"

#include <cstdio>
#include <cstring>

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::recomp;

int main(int argc, char** argv) {
    if (argc != 2 || !std::strcmp(argv[1], "--help")) {
        std::printf("nue_sh_recomp <config.toml>\n  translates the program named in the configuration to C++ (src/legacy/sh/README.md)\n");
        return argc == 2 ? 0 : 2;
    }
    std::string error;
    Config config;
    Program program;
    if (!read_config(argv[1], &config, &error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }
    if (!read_program(config, &program, &error)) { std::fprintf(stderr, "ERROR: unable to load the program: %s\n", error.c_str()); return 1; }

    Problems problems;
    Analysis analysis = analyse(program, config, problems);
    if (program.profile == Profile::sh4) follow_modes(program, config, analysis);
    if (!config.analysis.empty() && !write_analysis(config.analysis, program, analysis)) { std::fprintf(stderr, "ERROR: cannot write %s\n", config.analysis.c_str()); return 1; }
    if (!write_output(program, config, analysis, problems)) { std::fprintf(stderr, "ERROR: cannot write the output in %s\n", config.output.c_str()); return 1; }

    for (const Problem& p : problems.list()) std::fprintf(stderr, "%08X: %s\n", p.address, p.text.c_str());
    for (size_t i = 0; i < analysis.coverage.size(); ++i) {
        const Analysis::Coverage& c = analysis.coverage[i];
        std::printf("%s: %u bytes of code, %u of literals, %u of tables, %u not known\n", program.sections[i].name.c_str(), c.code, c.literals, c.tables, c.unknown);
    }
    std::printf("%s: %zu functions, %zu problems\n", config.name.c_str(), analysis.functions.size(), problems.list().size());
    if (!problems.list().empty() && !config.allow_unresolved) { std::fprintf(stderr, "ERROR: failing because of the problems above\n"); return 1; }
    return 0;
}
