// nue_sm83_recomp <config.toml>: a cartridge of the Game Boy or the Game Boy Color -> C++. See config/config.hpp for the file, include/nue_legacy/sm83/recomp.h for what comes out.
#include "emit/emit.hpp"

#include <cstdio>
#include <cstring>

using namespace nue::legacy::sm83::recomp;

int main(int argc, char** argv) {
    if (argc != 2 || !std::strcmp(argv[1], "--help")) {
        std::printf("nue_sm83_recomp <config.toml>\n  translates the cartridge named in the configuration to C++ (src/legacy/sm83/README.md)\n");
        return argc == 2 ? 0 : 2;
    }
    std::string error;
    Config config;
    if (!read_config(argv[1], &config, &error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }

    Problems problems;
    const Analysis analysis = analyse(config, problems);
    if (!config.analysis.empty() && !write_analysis(config.analysis, analysis)) { std::fprintf(stderr, "ERROR: cannot write %s\n", config.analysis.c_str()); return 1; }
    if (!write_output(config, analysis, problems)) { std::fprintf(stderr, "ERROR: cannot write the output in %s\n", config.output.c_str()); return 1; }

    for (const Problem& p : problems.list()) std::fprintf(stderr, "%02X:%04X: %s\n", p.where.bank, p.where.address, p.text.c_str());
    std::printf("%s: %zu instructions, %zu places left to the run loop (%s/%s.report.txt), %zu problems\n", config.name.c_str(), analysis.code.size(), analysis.unresolved.size(), config.output.c_str(),
                config.name.c_str(), problems.list().size());
    if (!problems.list().empty() && !config.allow_unresolved) { std::fprintf(stderr, "ERROR: failing because of the problems above\n"); return 1; }
    return 0;
}
