// nue_arm_recomp <options.toml>: a program folder (nue_legacy/arm/program.hpp) -> C++. README.md of src/legacy/arm has the options.
#include "tool/unit.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::arm;
    using namespace nue::legacy::arm::tool;
    if (argc != 2) return std::fprintf(stderr, "usage: nue_arm_recomp <options.toml>\n"), 2;
    Unit unit;
    std::string error;
    if (!read_options(argv[1], unit.options, &error) || !load(unit.options.program, unit.program, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    if (unit.program.isa == Isa::A64) a64::translate(unit);
    else a32::translate(unit);
    if (!write_files(unit, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    constexpr size_t kShown = 50;
    for (size_t i = 0; i < unit.problems.size() && i < kShown; ++i) std::fprintf(stderr, "%s\n", unit.problems[i].c_str());
    if (unit.problems.size() > kShown) std::fprintf(stderr, "... and %zu more\n", unit.problems.size() - kShown);
    std::printf("%s: %zu functions, %zu entries, %zu problems, %zu notes\n", unit.program.name.c_str(), unit.code.size(), unit.entries.size(), unit.problems.size(), unit.notes.size());
    if (unit.code.empty()) return std::fprintf(stderr, "ERROR: no code in %s\n", unit.options.program.string().c_str()), 1;
    if (!unit.problems.empty() && !unit.options.allow_problems) return std::fprintf(stderr, "ERROR: failing because of the problems above (allow_problems = true makes them stops at run time)\n"), 1;
    return 0;
}
