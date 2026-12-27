#include "emit/out_module.hpp"
#include "emit/out_file.hpp"
#include "nue_legacy/sh/module.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace nue::legacy::sh::recomp {
namespace {

#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
std::string format(const char* text, ...) {
    char line[192];
    va_list args;
    va_start(args, text);
    std::vsnprintf(line, sizeof line, text, args);
    va_end(args);
    return line;
}

// A string of C++ with the same bytes. Three octal digits always: what comes next cannot become part of them.
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        const unsigned byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\' || c == '?' || byte < 0x20 || byte >= 0x7F) out += format("\\%03o", byte);
        else out += c;
    }
    return out + "\"";
}

}  // namespace

std::string module_text(const Program& program, const Config& config, const Analysis& analysis, const Names& names) {
    std::string out = std::string(kWritten) + "#include \"" + config.name + ".h\"\n\nnamespace {\nnamespace written {\n";
    std::string sections;
    unsigned count = 0;
    for (uint32_t s = 0; s < program.sections.size(); ++s) {
        const ProgramSection& section = program.sections[s];
        std::string entries;
        unsigned functions = 0;
        for (size_t f = 0; f < analysis.functions.size(); ++f) {
            const GuestFunction& g = analysis.functions[f];
            if (g.section != s) continue;
            uint32_t end = g.address;
            for (const Block& b : g.blocks) end = std::max(end, b.end);
            entries += format("    {0x%Xu, 0x%Xu, &", unsigned(g.address - section.address), unsigned(end - g.address)) + names.of(f) + "},\n";
            ++functions;
        }
        if (!functions) continue;                                // data, or nothing that anybody can call
        std::vector<CodeRange> ranges;
        if (s < analysis.used.size()) for (const ProgramRange& r : analysis.used[s]) ranges.push_back({r.address - section.address, r.size});
        const uint32_t bytes = uint32_t(section.bytes.size()), checked = uint32_t(ranges.size());
        out += format("constexpr ::nue::legacy::sh::CodeEntry entries_%u[] = {\n", s) + entries + "};\n";
        if (checked) {
            out += format("constexpr ::nue::legacy::sh::CodeRange checked_%u[] = {", s);
            for (uint32_t r = 0; r < checked; ++r) out += (r % 12 ? " " : "\n    ") + format("{0x%Xu, 0x%Xu},", unsigned(ranges[r].offset), unsigned(ranges[r].size));
            out += "\n};\n";
        }
        const unsigned long long hash = code_hash(section.bytes.data(), bytes, ranges.data(), checked), head = code_hash(section.bytes.data(), bytes, ranges.data(), checked, kHeadBytes);
        sections += "    {" + quoted(section.name) + format(", 0x%08Xu, 0x%Xu, ", unsigned(section.address), unsigned(bytes)) + (checked ? format("checked_%u", s) : std::string("nullptr")) +
                    format(", %u, 0x%016llXull, 0x%016llXull, entries_%u, %u, %s},\n", unsigned(checked), hash, head, s, functions, section.resident ? "true" : "false");
        ++count;
    }
    if (count) out += "constexpr ::nue::legacy::sh::CodeSection sections[] = {\n" + sections + "};\n";
    out += "}  // namespace written\n}  // namespace\n\n";
    out += "const ::nue::legacy::sh::CodeModule " + names.module() + " = {::nue::legacy::sh::kCodeModuleVersion, SH_PROFILE, " + quoted(config.name) + format(", 0x%08Xu, ", unsigned(program.entry)) +
           (count ? "written::sections" : "nullptr") + format(", %u};\n", count);
    return out;
}

}  // namespace nue::legacy::sh::recomp
