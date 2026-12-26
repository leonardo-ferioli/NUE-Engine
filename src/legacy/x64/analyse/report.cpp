// What the analysis found, as TOML that --config takes back: a port can freeze it, read it and correct it (program.h).
#include "program.h"

#include <cinttypes>
#include <cstdio>

namespace nue::x64recomp {

bool write_analysis(const Program& program, const std::string& path, std::string& error) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { error = "cannot write " + path; return false; }
    std::fprintf(f, "# What nue_x64_recomp found in %s. Addresses are relative to the start of the image.\nfunctions = [\n", program.image.path.c_str());
    for (const auto& [rva, function] : program.functions) {
        const uint64_t end = function.steps.empty() ? rva : function.steps.back().next();
        std::fprintf(f, "    { address = 0x%" PRIx64 ", size = 0x%" PRIx64 " },\n", rva, end > rva ? end - rva : 0);
    }
    std::fprintf(f, "]\njump_tables = [\n");
    for (const auto& [rva, function] : program.functions)
        for (const JumpTable& t : function.tables)
            if (t.table != kNone && t.index_table == kNone)
                std::fprintf(f, "    { jump = 0x%" PRIx64 ", table = 0x%" PRIx64 ", count = %zu, kind = \"%s\" },\n", t.jump, t.table, t.targets.size(),
                             t.kind == JumpTable::Absolute64 ? "absolute" : t.kind == JumpTable::ImageRelative32 ? "image" : "relative");
    std::fprintf(f, "]\n");
    const bool good = std::ferror(f) == 0;
    if (std::fclose(f) != 0 || !good) { error = "cannot write " + path; return false; }
    return true;
}

}  // namespace nue::x64recomp
