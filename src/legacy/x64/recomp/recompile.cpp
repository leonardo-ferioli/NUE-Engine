#include "recompile.h"
#include "families.h"
#include "output.h"

#include <cstdio>

namespace nue::x64recomp {

int recompile(const Config& config) {
    register_all_families();
    Program program;
    program.config = config;
    std::string error;
    if (!read_image(config.image_path, config.raw, program.image, error)) { std::fprintf(stderr, "ERROR: Unable to load the executable: %s\n", error.c_str()); return 1; }
    program.image.name = config.name;
    program.image.abi = config.abi_given ? config.abi : program.image.format == ImageFormat::Pe ? Abi::Win64 : Abi::SysV;

    analyse(program);
    if (!config.emit_analysis_path.empty() && !write_analysis(program, config.emit_analysis_path, error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }
    std::vector<std::string> problems = program.problems;
    if (!write_code(program, problems, error)) { std::fprintf(stderr, "ERROR: %s\n", error.c_str()); return 1; }

    size_t instructions = 0;
    for (const auto& [rva, f] : program.functions) instructions += f.steps.size();
    std::printf("%s: %zu functions, %zu instructions, %zu problems\n", config.name.c_str(), program.functions.size(), instructions, problems.size());
    constexpr size_t kShown = 200;
    for (size_t i = 0; i < problems.size() && i < kShown; ++i) std::fprintf(stderr, "problem: %s\n", problems[i].c_str());
    if (problems.size() > kShown) std::fprintf(stderr, "... and %zu more\n", problems.size() - kShown);
    if (!problems.empty() && !config.allow_unresolved) { std::fprintf(stderr, "ERROR: failing because of the problems above\n"); return 1; }
    return 0;
}

}  // namespace nue::x64recomp
