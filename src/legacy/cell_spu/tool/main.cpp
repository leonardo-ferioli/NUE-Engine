// nue_spu_recomp <config.toml>: an SPU program file, or the bytes of a piece of SPU code -> C++. recomp/README.md has the options.
#include "recomp/unit.hpp"

#include <algorithm>
#include <cstdio>

namespace {
void print(const char* what, const std::vector<std::string>& lines) {
    constexpr size_t kMost = 100;
    for (size_t n = 0; n < std::min(lines.size(), kMost); ++n) std::fprintf(stderr, "%s: %s\n", what, lines[n].c_str());
    if (lines.size() > kMost) std::fprintf(stderr, "... and %zu more\n", lines.size() - kMost);
}
}  // namespace

int main(int argc, char** argv) {
    using namespace nue::legacy::cell_spu::tool;
    if (argc != 2) return std::fprintf(stderr, "usage: nue_spu_recomp <config.toml>\n"), 2;
    Unit unit;
    std::string error;
    if (!read_options(argv[1], unit.options, &error) || !open_program(unit, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    find_functions(unit);
    print("note", unit.notes);
    print("problem", unit.problems);
    if (unit.functions.empty()) return std::fprintf(stderr, "ERROR: no code in %s\n", unit.options.file.string().c_str()), 1;
    if (!write_files(unit, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    std::printf("%s: %zu instructions in %zu functions, %05X to %05X, %zu problems\n", unit.program.name.c_str(), unit.code.count(), unit.functions.size(), unsigned(unit.begin), unsigned(unit.end),
                unit.problems.size());
    if (!unit.problems.empty() && !unit.options.allow_unresolved) return std::fprintf(stderr, "ERROR: failing because of the problems above (allow_unresolved = true leaves them to the host at run time)\n"), 1;
    return 0;
}
