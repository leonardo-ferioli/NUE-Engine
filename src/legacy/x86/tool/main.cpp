// nue_x86_recomp <config.toml>: a program folder (nue_legacy/x86/program.hpp) -> C++. README.md has the options.
#include "recomp/unit.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::x86::tool;
    if (argc != 2) return std::fprintf(stderr, "usage: nue_x86_recomp <config.toml>\n"), 2;
    Unit unit;
    std::string error;
    if (!read_options(argv[1], unit.options, &error) || !open_program(unit, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    find_functions(unit);
    if (!write_files(unit, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    constexpr size_t kShown = 50;
    for (size_t i = 0; i < unit.problems.size() && i < kShown; ++i) std::fprintf(stderr, "%s\n", unit.problems[i].c_str());
    if (unit.problems.size() > kShown) std::fprintf(stderr, "... and %zu more\n", unit.problems.size() - kShown);
    std::printf("%s: %zu functions, %zu problems\n", unit.program.name.c_str(), unit.functions.size(), unit.problems.size());
    std::printf("%s\n", summary(unit).c_str());
    if (unit.functions.empty()) return std::fprintf(stderr, "ERROR: no code in %s\n", unit.options.program.string().c_str()), 1;
    if (!unit.problems.empty() && !unit.options.allow_unresolved) return std::fprintf(stderr, "ERROR: failing because of the problems above (allow_unresolved = true makes them stops at run time)\n"), 1;
    return 0;
}
