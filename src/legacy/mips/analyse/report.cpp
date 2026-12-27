// The result of the analysis as a file: the two lists that a configuration takes (config/config.hpp), so that what was found can be corrected by hand and given back.
#include "analyse/analysis.hpp"

#include <cstdio>
#include <filesystem>
#include <memory>

namespace nue::legacy::mips::recomp {

namespace {
struct Close { void operator()(std::FILE* f) const { std::fclose(f); } };

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (u < 0x20 || u == 0x7F) { char code[8]; std::snprintf(code, sizeof code, "\\u%04X", unsigned(u)); out += code; }
        else out += c;
    }
    return out + '"';
}

// Whether another code section has something at this address: a configuration knows places by their address only.
bool shared(const Program& program, uint32_t section, uint32_t address) {
    for (uint32_t n = 0; n < program.sections.size(); ++n) if (n != section && program.sections[n].code && address - program.sections[n].address < program.sections[n].size) return true;
    return false;
}
}  // namespace

bool write_analysis(const std::string& path, const Program& program, const Analysis& analysis) {
    std::error_code ignored;
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    if (!folder.empty()) std::filesystem::create_directories(folder, ignored);
    std::unique_ptr<std::FILE, Close> file(std::fopen(path.c_str(), "wb"));
    if (!file) return false;
    std::FILE* f = file.get();
    std::fprintf(f, "# What nue_mips_recomp found: %zu functions. Put under [main] of a configuration, these lists give the same functions and jump tables again.\n", analysis.functions.size());

    std::fprintf(f, "functions = [\n");
    uint32_t section = ~0u;
    for (const GuestFunction& g : analysis.functions) {
        if (g.section != section) {
            section = g.section;
            const ProgramSection& s = program.sections[section];
            std::fprintf(f, "    # section %u, 0x%08X to 0x%08X\n", unsigned(section), unsigned(s.address), unsigned(s.address + s.size));
        }
        std::fprintf(f, "    { address = 0x%08X, size = 0x%X", unsigned(g.address), unsigned(g.size));
        if (!g.name.empty()) std::fprintf(f, ", name = %s", quoted(g.name).c_str());
        std::fprintf(f, " },");
        if (!g.pointer_jumps.empty()) {
            std::fprintf(f, "    # jumps through a pointer at");
            for (uint32_t at : g.pointer_jumps) std::fprintf(f, " 0x%08X", unsigned(at));
        }
        std::fprintf(f, "\n");
    }
    std::fprintf(f, "]\njump_tables = [\n");
    for (const GuestFunction& g : analysis.functions) for (const JumpTable& t : g.tables) {
        // One that was found is found again. With another overlay at the same address it cannot be said here whose it is.
        const bool comment = t.table && shared(program, g.section, t.jump);
        std::fprintf(f, "    %s{ jump = 0x%08X, targets = [", comment ? "# in one of several sections: " : "", unsigned(t.jump));
        for (size_t n = 0; n < t.targets.size(); ++n) std::fprintf(f, "%s0x%08X", n ? ", " : "", unsigned(t.targets[n]));
        std::fprintf(f, "] },");
        if (t.table) std::fprintf(f, "    # table at 0x%08X", unsigned(t.table));
        std::fprintf(f, "\n");
    }
    std::fprintf(f, "]\n");
    const bool written = !std::ferror(f);
    return std::fclose(file.release()) == 0 && written;
}

}  // namespace nue::legacy::mips::recomp
