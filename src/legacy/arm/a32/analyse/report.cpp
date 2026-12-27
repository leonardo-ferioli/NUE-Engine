// What is said at the end: problems for proven code, notes for the rest, and a summary. The tool prints the problems; <name>.analysis.txt beside the generated code has all
// of it and the list of functions, for the person who writes the options.
#include "a32/analyse/find.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string word_of(const Image& image, uint32_t pc, bool thumb) { return thumb ? fmt::format("{:04X}", image.read(pc, 2)) : fmt::format("{:08X}", image.read(pc, 4)); }

std::string text_of(const Trouble& t, const std::string& name, const CodeFunction& f, const Image& image) {
    const bool thumb = f.key & 1;
    const auto at = [&](uint32_t pc) { return format(image.instruction(pc | uint32_t(thumb))); };
    switch (t.kind) {
        case Trouble::NoInstruction: {
            const char* const why = image.instruction(t.pc | uint32_t(thumb)).why;
            return fmt::format("{}: {:08X} is reached as code, and {} is no instruction of this processor{}{}. If a call before it does not come back, name what it calls in no_return; "
                               "if this is data, name it in [[data]]", name, t.pc, word_of(image, t.pc, thumb), why ? ": " : "", why ? why : "");
        }
        case Trouble::Outside: return fmt::format("{}: behind {:08X} ({}) the code goes on at {:08X}, where the program has none", name, t.from, at(t.from), t.pc);
        case Trouble::Data: return fmt::format("{}: behind {:08X} ({}) the code goes on at {:08X}, which the loader or [[data]] calls data", name, t.from, at(t.from), t.pc);
        case Trouble::OwnData: return fmt::format("{}: {:08X} is a literal or a table of this function and is reached as code. If the call at {:08X} ({}) does not come back, name what it "
                                                  "calls in no_return", name, t.pc, t.from, at(t.from));
        case Trouble::Length: return fmt::format("{}: {:08X} {}: a jump through a table, and nothing before it says how long the table is. If this is all of it, write into the options\n{}",
                                                 name, t.pc, at(t.pc), t.text);
        case Trouble::Computed: return fmt::format("{}: {:08X} {}: a jump to a place that is worked out from something unknown. Write where it can go into the options\n{}", name, t.pc, at(t.pc),
                                                   t.text);
    }
    return name;
}

}  // namespace

void Finder::report(Analysis& a) {
    const std::string& program = unit_.program.name;
    std::set<std::pair<uint32_t, int>> said;                            // a tail that several functions have is one problem
    struct { size_t arm = 0, thumb = 0, guessed = 0, instructions = 0, switches = 0, landings = 0, silent = 0, unknown = 0, elsewhere = 0; } n;
    std::set<uint32_t> out;
    for (const auto& [key, w] : functions_) if (!proven_.count(key)) if (const char* const why = against(key, w, false)) {
        unit_.note("{:08X}: only guessed functions lead there, and {}: left out", key, why);
        ++count_.dropped;
        out.insert(key);
    }
    for (auto& [key, w] : functions_) {
        if (out.count(key)) continue;
        CodeFunction& f = w.function;
        const bool proven = proven_.count(key) != 0;
        f.name = fmt::format("{}_{:08X}{}", program, key & ~1u, key & 1 ? "t" : "");
        f.guess = !proven;
        f.returns = !known_.no_return.count(key);
        add_landings(f, a.returns_twice);
        for (const Trouble& t : w.troubles) {
            if (!said.emplace(t.pc, int(t.kind)).second) continue;
            const std::string text = text_of(t, f.name, f, image_);
            (proven ? unit_.problems : unit_.notes).push_back(text);
        }
        for (const auto& [at, bytes] : f.data) if (!w.tables.count(at)) a.constants.insert(at);
        for (const auto& [pc, site] : f.sites) {
            n.switches += site.way == Way::Switch;
            n.elsewhere += site.target != kUnknown && !image_.code(site.target & ~1u);
        }
        ++(key & 1 ? n.thumb : n.arm);
        n.guessed += f.guess;
        n.instructions += f.code.size();
        n.landings += f.landings.size();
        n.silent += !f.returns;
        n.unknown += w.unknown.size();
        a.functions.emplace(key, std::move(f));
    }
    std::vector<std::string> summary;
    summary.push_back(fmt::format("{}: {} functions ({} ARM, {} Thumb) with {} instructions; {} of them are there because a pointer names them", program, n.arm + n.thumb, n.arm, n.thumb,
                                  n.instructions, n.guessed));
    summary.push_back(fmt::format("{}: {} switches, {} landings, {} functions that do not come back, {} that come back twice, {} places where functions share code", program, n.switches, n.landings,
                                  n.silent, a.returns_twice.size(), count_.shared));
    summary.push_back(fmt::format("{}: {} jumps and calls whose place only the running guest knows, {} to places outside this program", program, n.unknown, n.elsewhere));
    summary.push_back(fmt::format("{}: {} words may be addresses of code that nothing calls; {} were taken for functions and dropped again", program, count_.words, count_.dropped));
    unit_.notes.insert(unit_.notes.begin(), summary.begin(), summary.end());

    if (unit_.options.out.empty()) return;
    std::string text = fmt::format("{} problems, {} notes\n", unit_.problems.size(), unit_.notes.size());
    for (const std::string& s : unit_.problems) text += "\nproblem: " + s + "\n";
    text += "\n";
    for (const std::string& s : unit_.notes) text += "note: " + s + "\n";
    text += "\nfunction, bytes from its first to its last instruction, instructions\n";
    for (const auto& [key, f] : a.functions)
        text += fmt::format("{} {:08X}..{:08X} {}{}{}{}{}\n", f.name, f.first(), f.end(), f.code.size(), f.guess ? " (a pointer names it)" : "", f.returns ? "" : " (does not come back)",
                            a.returns_twice.count(key) ? " (comes back twice)" : "", f.landings.empty() ? "" : fmt::format(" ({} landings)", f.landings.size()));
    std::error_code code;
    std::filesystem::create_directories(unit_.options.out, code);
    const std::filesystem::path file = unit_.options.out / (program + ".analysis.txt");
    std::ifstream old(file, std::ios::binary);
    std::stringstream was;
    if (old && (was << old.rdbuf(), was.str() == text)) return;         // unchanged
    old.close();
    std::ofstream(file, std::ios::binary) << text;
}

}  // namespace nue::legacy::arm::tool::a32
