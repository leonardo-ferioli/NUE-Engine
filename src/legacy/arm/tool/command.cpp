#include "tool/command.hpp"

#include "a32/analyse/function.hpp"
#include "tool/statistics.hpp"
#include "tool/unit.hpp"

namespace nue::legacy::arm::tool {
namespace {
constexpr const char* kUsage =
    "usage: nue_arm_recomp <options.toml> [--stats] [--list]\n"
    "  --stats  what the run made: functions, instructions, bytes of C++, what was not resolved, by reason\n"
    "  --list   every function: address, instructions, bytes of C++, name\n"
    "src/legacy/arm/README.md has the options of the file.\n";
constexpr size_t kShown = 50;                           // problems on the console: more of them have one cause

// Options that say something about another kind of program. The ones that would only do nothing are notes, the ones that would do something else are errors.
bool fits(Unit& u, std::string* error) {
    Options& o = u.options;
    const bool wide = u.program.isa == Isa::A64;
    const auto wrong = [&](const char* key, const std::string& what) { *error = fmt::format("line {}: {}: {}", o.given[key], key, what); return false; };
    if (o.given.count("vectors_as_locals") && !wide && o.locals.vectors) return wrong("vectors_as_locals", fmt::format("{} is a program of the {}, which has no vector registers", u.program.name, isa_name(u.program.isa)));
    if (o.given.count("registers_as_locals") && !wide && o.locals.general != Locals::kUsual && o.locals.general > 15) return wrong("registers_as_locals", "a 32-bit program has 15 registers for it");
    if (o.given.count("memory") && u.program.isa == Isa::V6K && !o.flat_memory) return wrong("memory", "a program of the v6k has flat memory");
    for (const char* const key : wide ? std::vector<const char*>{"landings", "safe_points", "memory", "extents", "cycles", "long_branches"} : std::vector<const char*>{"check_returns"})
        if (o.given.count(key)) u.note("line {} of the options: {} is for {} code and does nothing here", o.given[key], key, wide ? "32-bit" : "64-bit");
    return true;
}

// A far branch of Thumb is a bl whose return address nobody reads. The analysis finds the usual ones; for the others the place where they go is a function that nobody
// comes back from, which is the same to everything behind the bl.
void long_branches(Unit& u) {
    if (u.program.isa == Isa::A64) return;
    const a32::Image image(u.program);
    for (const uint64_t at : u.options.long_branches) {
        const a32::Instr i = at <= 0xFFFFFFFF ? image.instruction(uint32_t(at) | 1) : a32::Instr();
        if (i.op == a32::Op::Bl && i.target != a32::kUnknown) u.options.no_return.insert(i.target);
        else u.problem("long_branches: there is no Thumb bl at {:X}", at);
    }
}
}  // namespace

int command(const std::vector<std::string>& arguments, Said& said) {
    std::string path;
    bool stats = false, list = false;
    for (const std::string& a : arguments) {
        if (a == "--stats") stats = true;
        else if (a == "--list") list = true;
        else if (a == "--help") return said.out += kUsage, 0;
        else if (a.starts_with("--") || !path.empty()) return said.err += "ERROR: " + (a.starts_with("--") ? "there is no " + a : "one file with options, and " + a + " is a second") + "\n" + kUsage, 2;
        else path = a;
    }
    if (path.empty()) return said.err += kUsage, 2;

    Unit u;
    std::string error;
    if (!read_options(path, u.options, &error) || !load(u.options.program, u.program, &error)) return said.err += "ERROR: " + error + "\n", 1;
    if (!fits(u, &error)) return said.err += "ERROR: " + path + ": " + error + "\n", 1;
    long_branches(u);
    const bool comments = u.options.comments, count = stats || list;
    if (count) u.options.comments = true;                                                       // to count by; they go again if nobody wants them
    if (u.program.isa == Isa::A64) a64::translate(u);
    else a32::translate(u);
    if (count) count_instructions(u, !comments);
    keep_registers(u);
    if (!write_files(u, &error)) return said.err += "ERROR: " + error + "\n", 1;

    for (size_t i = 0; i < u.problems.size() && i < kShown; ++i) said.err += u.problems[i] + "\n";
    if (u.problems.size() > kShown) said.err += fmt::format("... and {} more\n", u.problems.size() - kShown);
    said.out += fmt::format("{}: {} functions, {} entries, {} problems, {} notes\n", u.program.name, u.code.size(), u.entries.size(), u.problems.size(), u.notes.size());
    if (stats) said.out += statistics(u);
    if (list) said.out += function_list(u);
    if (u.code.empty()) return said.err += "ERROR: no code in " + u.options.program.string() + "\n", 1;
    if (!u.problems.empty() && !u.options.allow_problems) return said.err += "ERROR: failing because of the problems above (allow_problems = true makes them stops at run time)\n", 1;
    return 0;
}

}  // namespace nue::legacy::arm::tool
