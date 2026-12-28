// What the analysis found, as TOML that --config takes back: a port can freeze it, read it and correct it (program.h).
#include "program.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>

namespace nue::x64recomp {
namespace {

// The end of what stands at the start of the function in one piece: the extent of the image's tables, or as far as its instructions follow one another.
uint64_t end_of(const Program& program, const Function& f) {
    for (const Extent& e : f.parts)
        if (e.begin == f.rva) return e.end;
    uint64_t end = f.rva;
    const auto after = program.functions.upper_bound(f.rva);
    for (const Step& s : f.steps)
        if (s.rva >= f.rva && (after == program.functions.end() || s.rva < after->first)) end = std::max(end, s.next());
    return end;
}

}  // namespace

bool write_analysis(const Program& program, const std::string& path, std::string& error) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { error = "cannot write " + path; return false; }
    std::fprintf(f, "# What nue_x64_recomp found in %s. Addresses are relative to the start of the image.\n", program.image.path.c_str());
    for (const std::string& note : program.notes) std::fprintf(f, "# %s\n", note.c_str());
    std::fprintf(f, "functions = [\n");
    for (const auto& [rva, function] : program.functions) {
        const char* origin = "";
        if (function.origin == Origin::Guess) origin = "   # a guess";
        if (function.origin == Origin::Pointer) origin = "   # its address is in data or in a register";
        std::fprintf(f, "    { address = 0x%" PRIx64 ", size = 0x%" PRIx64 " },%s\n", rva, end_of(program, function) - rva, origin);
    }
    std::fprintf(f, "]\nno_return = [\n");
    for (const auto& [rva, function] : program.functions)
        if (function.no_return) std::fprintf(f, "    0x%" PRIx64 ",\n", rva);
    std::fprintf(f, "]\njump_tables = [\n");
    for (const auto& [rva, function] : program.functions)
        for (const JumpTable& t : function.tables) {
            // The configuration has no words for a table of bytes in front, and none for entries relative to a third place: those are found again each time.
            const bool taken_back = t.index_table == kNone && t.base == kNone;
            std::fprintf(f, "    %s{ jump = 0x%" PRIx64 ", table = 0x%" PRIx64 ", count = %zu, kind = \"%s\" },", taken_back ? "" : "# ", t.jump, t.table,
                         t.targets.size(), t.kind == JumpTable::Absolute64 ? "absolute" : t.kind == JumpTable::ImageRelative32 ? "image" : "relative");
            if (t.index_table != kNone) std::fprintf(f, "   # behind a table of bytes at 0x%" PRIx64, t.index_table);
            if (t.base != kNone) std::fprintf(f, "   # entries relative to 0x%" PRIx64, t.base);
            std::fprintf(f, "%s\n", t.bounded ? "" : "   # no check was found: read for as long as it made sense");
        }
    std::fprintf(f, "]\n");
    const bool good = std::ferror(f) == 0;
    if (std::fclose(f) != 0 || !good) { error = "cannot write " + path; return false; }
    return true;
}

}  // namespace nue::x64recomp
