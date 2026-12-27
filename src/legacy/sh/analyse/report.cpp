#include "analyse/report.hpp"

#include <cstdio>
#include <memory>

namespace nue::legacy::sh::recomp {

namespace discovery {

std::vector<Analysis::Coverage> coverage_of(const Discovery& d) {
    std::vector<Analysis::Coverage> out;
    for (const Section& s : d.sections) {
        Analysis::Coverage c;
        const SectionMap& map = *s.map;
        for (uint32_t at = 0; at < map.bytes; at += 2) {
            const uint32_t size = map.bytes - at < 2 ? 1 : 2;
            const uint8_t role = map.role(map.begin + at);
            (role & kCode ? c.code : role & kLiteral ? c.literals : role & kTable ? c.tables : c.unknown) += size;
        }
        out.push_back(c);
    }
    return out;
}

}  // namespace discovery

namespace {

struct Close { void operator()(std::FILE* f) const { std::fclose(f); } };

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) { char code[8]; std::snprintf(code, sizeof code, "\\u%04X", unsigned(static_cast<unsigned char>(c))); out += code; }
        else out += c;
    }
    return out + "\"";
}

const char* found_text(GuestFunction::Found found) {
    static constexpr const char* names[] = {"the entry point", "named", "called", "jumped to", "a handler of the processor", "a pointer names it", "a stack frame between functions"};
    return names[size_t(found)];
}

}  // namespace

// [[section]] tables, as config.hpp describes them. Read back with the same program they give the same functions, jump tables and literals; how a function was found and how long it is are comments.
bool write_analysis(const std::string& path, const Program& program, const Analysis& analysis) {
    std::unique_ptr<std::FILE, Close> file(std::fopen(path.c_str(), "wb"));
    if (!file) return false;
    std::FILE* f = file.get();
    std::fprintf(f, "# Written by nue_sh_recomp: what it found in %s. In the form of its configuration, to take lines from.\n", quoted(program.name).c_str());
    for (uint32_t s = 0; s < program.sections.size(); ++s) {
        const Analysis::Coverage c = s < analysis.coverage.size() ? analysis.coverage[s] : Analysis::Coverage{};
        std::fprintf(f, "\n# %u bytes of code, %u of literals, %u of jump tables, %u not known\n[[section]]\nname = %s\n", unsigned(c.code), unsigned(c.literals), unsigned(c.tables), unsigned(c.unknown),
                     quoted(program.sections[s].name).c_str());
        std::fprintf(f, "functions = [\n");
        for (const GuestFunction& g : analysis.functions) if (g.section == s) {
            uint32_t bytes = 0;
            for (const Block& b : g.blocks) bytes += b.end - b.address;
            std::fprintf(f, "    { address = 0x%08X", unsigned(g.address));
            if (!g.name.empty()) std::fprintf(f, ", name = %s", quoted(g.name).c_str());
            std::fprintf(f, " },    # %s, %u bytes%s\n", found_text(g.found), unsigned(bytes), g.nowhere.empty() ? "" : ", goes on where there is no code");
        }
        std::fprintf(f, "]\n");
        bool any = false;
        for (const auto& [section, address] : analysis.changing_literals) if (section == s) {
            std::fprintf(f, "%s0x%08X", any ? ", " : "changing_literals = [ ", unsigned(address));
            any = true;
        }
        if (any) std::fprintf(f, " ]\n");
        // A table is written once, whatever number of functions have its jump: each of them has some of its targets as functions of their own. A jump that nobody understands has nothing to write.
        std::map<uint32_t, std::vector<uint32_t>> tables;
        for (const GuestFunction& g : analysis.functions) if (g.section == s) for (const JumpTable& t : g.tables) {
            if (t.open || tables.count(t.jump)) continue;
            std::vector<uint32_t>& all = tables[t.jump];
            for (const std::vector<uint32_t>* part : {&t.targets, &t.outside}) for (uint32_t to : *part) all.push_back(to + t.view);
        }
        if (tables.empty()) continue;
        std::fprintf(f, "jump_tables = [\n");
        for (const auto& [jump, targets] : tables) {
            std::fprintf(f, "    { jump = 0x%08X, targets = [", unsigned(jump));
            for (size_t k = 0; k < targets.size(); ++k) std::fprintf(f, "%s0x%08X", k ? ", " : "", unsigned(targets[k]));
            std::fprintf(f, "] },\n");
        }
        std::fprintf(f, "]\n");
    }
    return !std::ferror(f);
}

}  // namespace nue::legacy::sh::recomp
