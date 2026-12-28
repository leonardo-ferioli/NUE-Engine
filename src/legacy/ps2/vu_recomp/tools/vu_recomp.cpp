// nue_ps2_vu_recomp <config.toml>: programs of the vector units -> C++. config/config.hpp has the file, include/nue_legacy/ps2/vu_recomp/translate.hpp what comes out.
#include "config/config.hpp"

#include <cstdio>
#include <cstring>

using namespace nue::legacy::ps2::vu_recomp;

namespace {

int failed(const std::string& error) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
}

bool scan_file(const ScanFile& s, std::vector<ProgramCode>& programs, std::string& error) {
    std::FILE* const f = std::fopen(s.file.c_str(), "rb");
    if (!f) { error = "cannot open " + s.file; return false; }
    std::vector<uint8_t> bytes, part(1 << 16);
    while (const size_t n = std::fread(part.data(), 1, part.size(), f)) bytes.insert(bytes.end(), part.begin(), part.begin() + ptrdiff_t(n));
    std::fclose(f);
    ScanResult found = scan(bytes, s.options);
    if (found.continues) add_continuations(found.programs);
    std::printf("%s: %u packets, %u sections, %zu programs\n", s.file.c_str(), found.packets, found.sections, found.programs.size());
    for (ProgramCode& p : found.programs) {
        if (!s.save.empty() && !write_program(s.save, p.unit, p.start, p.begin, p.code)) { error = "cannot write to " + s.save; return false; }
        programs.push_back(std::move(p));
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || !std::strcmp(argv[1], "--help")) {
        std::printf("nue_ps2_vu_recomp <config.toml>\n  translates programs of the PlayStation 2's vector units to C++ (src/legacy/ps2/vu_recomp/README.md)\n");
        return argc == 2 ? 0 : 2;
    }
    std::string error;
    Config config;
    if (!read_config(argv[1], config, error)) return failed(error);
    std::vector<ProgramCode> programs;
    for (const std::string& folder : config.programs) if (!read_programs(folder, programs, error)) return failed(error);
    for (const ScanFile& s : config.scans) if (!scan_file(s, programs, error)) return failed(error);

    std::vector<Translation> made;
    size_t pairs = 0, nodes = 0, skipped = 0;
    for (ProgramCode& p : programs) {
        bool skip = false;
        for (const ProgramNote& note : config.notes) if (p.name.compare(0, note.name.size(), note.name) == 0) {
            p.targets.insert(p.targets.end(), note.targets.begin(), note.targets.end());
            skip = skip || note.skip;
        }
        if (skip) { ++skipped; continue; }
        made.push_back(translate(p, config.options));
        const Translation& t = made.back();
        pairs += t.pairs;
        nodes += t.nodes;
        for (const std::string& note : t.notes) std::printf("%s: %s\n", t.name.c_str(), note.c_str());
    }
    if (!write_files(config.output, output(made, config.name, config.files), error)) return failed(error);
    std::printf("%s: %zu programs, %zu instructions, %zu with those that are translated more than once; %zu left to the interpreter\n", config.name.c_str(), made.size(), pairs, nodes, skipped);
    return 0;
}
