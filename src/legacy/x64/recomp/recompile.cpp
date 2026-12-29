#include "recompile.h"
#include "families.h"
#include "output.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace nue::x64recomp {
namespace {

// The instructions that lead to the place of a problem, `<name>+<rva>: ...`: whoever has to write a jump table or a start in the configuration reads them.
void show_code(const Program& program, const std::string& problem) {
    const std::string name = program.image.name + "+";
    if (problem.compare(0, name.size(), name) != 0) return;
    const uint64_t rva = std::strtoull(problem.c_str() + name.size(), nullptr, 16);
    const Function* f = owner_of(program, rva);
    if (!f) return;
    constexpr std::ptrdiff_t kBefore = 24;
    const auto here = std::upper_bound(f->steps.begin(), f->steps.end(), rva, [](uint64_t v, const Step& s) { return v < s.rva; });
    for (auto s = here - std::min(kBefore, here - f->steps.begin()); s != here; ++s) {
        Decoded d;
        if (decode(program.image, s->rva, d)) std::fprintf(stderr, "    %llx: %s\n", static_cast<unsigned long long>(s->rva), text_of(d).c_str());
    }
}

// How much text there is now, in the files that the list of write_code names.
uint64_t written_bytes(const Config& config) {
    std::ifstream list(config.out_dir + "/" + config.name + "_files.txt");
    uint64_t bytes = 0;
    for (std::string file; std::getline(list, file);) {
        std::error_code missing;
        const uintmax_t size = std::filesystem::file_size(config.out_dir + "/" + file, missing);
        if (!missing) bytes += size;
    }
    return bytes;
}

}  // namespace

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
    uint64_t bytes = 0;
    for (const auto& [rva, f] : program.functions) {
        instructions += f.steps.size();
        for (const Step& s : f.steps) bytes += s.length;
    }
    const auto kilobytes = [](uint64_t v) { return static_cast<unsigned long long>((v + 512) / 1024); };
    std::printf("%s: %zu functions, %zu instructions, %zu problems; %llu KB of code are %llu KB of C++\n", config.name.c_str(), program.functions.size(),
                instructions, problems.size(), kilobytes(bytes), kilobytes(written_bytes(config)));
    constexpr size_t kShown = 200, kWithCode = 10;
    for (size_t i = 0; i < problems.size() && i < kShown; ++i) {
        std::fprintf(stderr, "problem: %s\n", problems[i].c_str());
        if (i < kWithCode) show_code(program, problems[i]);
    }
    if (problems.size() > kShown) std::fprintf(stderr, "... and %zu more\n", problems.size() - kShown);
    if (!problems.empty() && !config.allow_unresolved) { std::fprintf(stderr, "ERROR: failing because of the problems above\n"); return 1; }
    return 0;
}

}  // namespace nue::x64recomp
