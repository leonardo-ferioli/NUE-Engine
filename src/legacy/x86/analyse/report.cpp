// What the analysis found, as configuration: frozen with `include` in [main], or corrected by hand. A second run with it finds the same functions and tables.
#include "analyse/passes.hpp"

#include <fmt/format.h>

#include <fstream>
#include <iterator>

namespace nue::legacy::x86::tool {
namespace {
constexpr const char* kNames[] = {"entry", "configured", "called", "resume", "seen", "tail", "pointer", "gap"};

template <class Set> std::string list(const Set& addresses) {
    std::string s = "[";
    size_t n = 0;
    for (const uint32_t a : addresses) s += fmt::format("{}0x{:08X}", n++ == 0 ? "" : n % 12 == 1 ? ",\n    " : ", ", a);
    return s + "]";
}
std::string list(const std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
    std::string s = "[";
    for (const auto& [begin, end] : ranges) s += fmt::format("{}[0x{:08X}, 0x{:08X}]", s.size() == 1 ? "" : ", ", begin, end);
    return s + "]";
}

struct Counts { size_t code = 0, data = 0, padding = 0, unknown = 0; };
Counts count(const Unit& unit) {
    Counts c;
    for (const auto& [section, cover] : unit.cover) {
        for (size_t n = 0; n < section->bytes.size(); ++n) {
            const uint8_t b = section->bytes[n];
            if (cover[n] == Discovery::Data) ++c.data;
            else if (cover[n] != Discovery::Unknown) ++c.code;
            else if (b == 0xCC || b == 0x90) ++c.padding;
            else ++c.unknown;
        }
    }
    return c;
}
}  // namespace

const char* start_name(Start s) { return kNames[size_t(s)]; }
bool start_from(const std::string& name, Start& start) {
    for (size_t n = 0; n < std::size(kNames); ++n) if (name == kNames[n]) { start = Start(n); return true; }
    return false;
}

std::string summary(const Unit& unit) {
    size_t by[std::size(kNames)] = {}, guessed = 0;
    for (const auto& [address, f] : unit.functions) ++by[size_t(f.start)];
    for (const auto& [at, table] : unit.jump_tables) guessed += !table.bounded;
    std::string s = "functions:";
    for (size_t n = 0; n < std::size(kNames); ++n) if (by[n]) s += fmt::format(" {} {}", by[n], kNames[n]);
    const Counts c = count(unit);
    return s + fmt::format("; {} do not return; {} jump tables, {} of them with a guessed end; code sections: {} bytes of instructions, {} of data, {} of padding, {} not reached", unit.no_return.size(),
        unit.jump_tables.size(), guessed, c.code, c.data, c.padding, c.unknown);
}

bool write_report(const Unit& unit, std::string* error) {
    std::string s = fmt::format("# Written by nue_x86_recomp: what it found in {}. [main] include = [\"this file\"] gives it back, whole or corrected; bytes and found may be left out.\n# {}\n\n", unit.program.name,
        summary(unit));
    s += "[analysis]\n";
    if (!unit.options.data.empty()) s += "data = " + list(unit.options.data) + "\n";
    s += "no_return = " + list(unit.no_return) + "\n";
    std::set<uint32_t> resume = unit.options.resume;
    for (const auto& [place, owner] : unit.resume) resume.insert(place);
    if (!resume.empty()) s += "resume = " + list(resume) + "\n";
    for (const auto& [at, table] : unit.jump_tables) {
        s += fmt::format("\n[[jump_table]]\nat = 0x{:08X}\ntargets = {}\n", at, list(table.targets));
        if (!table.bytes.empty()) s += "bytes = " + list(table.bytes) + "\n";
        if (!table.bounded) s += "bounded = false       # nothing before the jump says how long the table is\n";
    }
    for (const auto& [address, f] : unit.functions) {
        s += fmt::format("\n[[function]]\naddress = 0x{:08X}\nfound = \"{}\"\n", address, start_name(f.start));
        const auto given = unit.options.functions.find(address);
        if (given != unit.options.functions.end() && given->second) s += fmt::format("size = 0x{:X}\n", given->second);
    }
    std::error_code code;
    if (unit.options.report.has_parent_path()) std::filesystem::create_directories(unit.options.report.parent_path(), code);
    std::ofstream out(unit.options.report, std::ios::binary);
    out << s;
    out.close();
    if (!out && error) *error = "cannot write " + unit.options.report.string();
    return bool(out);
}

}  // namespace nue::legacy::x86::tool
