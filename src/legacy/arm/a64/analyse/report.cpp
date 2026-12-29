// The answer for the emitter, and what is said about it: problems for what is certain and not understood, with the lines for the options; notes for the rest; and
// <program>.analysis.txt beside the generated code, for the person who writes the options.
#include "a64/analyse/find.hpp"

#include <fstream>
#include <sstream>

namespace nue::legacy::arm::tool::a64::find {

// setjmp by its name or by its shape, and whatever ends by going there: it comes back twice to who called that.
std::set<uint32_t> Finder::twice() const {
    std::set<uint32_t> out = twice_names_;
    for (const auto& [offset, s] : starts_) if (s.found && s.found->returns.saves && !s.found->returns.goes && s.found->returns.comes_back) out.insert(offset);
    for (bool changed = !out.empty(); changed;) {
        changed = false;
        for (const auto& [offset, s] : starts_) {
            if (!s.found || out.count(offset)) continue;
            if (std::any_of(s.found->leaves.begin(), s.found->leaves.end(), [&](int64_t t) { return t >= 0 && out.count(uint32_t(t)); })) { out.insert(offset); changed = true; }
        }
    }
    return out;
}

std::string Finder::lines(const Unresolved& u) const {
    std::string text = fmt::format("[[switch]]\nat = 0x{:X}\ntargets = [", u.at);
    size_t n = 0;
    for (const uint32_t t : u.read) text += fmt::format("{}0x{:X}", n++ ? ", " : "", t);
    return text + "]";
}

Analysis Finder::answer() {
    Analysis a;
    a.returns_twice = twice();
    for (const auto& [offset, import] : module_.stubs) if (starts_.count(offset)) a.stubs[offset] = unit_.program.imports[import].name;
    std::set<uint32_t> said;                                            // a jump that a function and its parts have is one problem
    for (const auto& [offset, s] : starts_) {
        if (!s.found) continue;
        const Found& f = *s.found;
        CodeFunction c;
        c.offset = offset;
        c.size = s.size ? s.limit - offset : std::max(f.end - offset, 4u);
        c.name = fmt::format("{}_{:X}", unit_.program.name, offset);
        c.part = s.part;
        c.guess = s.guess;
        c.returns = !module_.marked(offset, Module::Silent);
        c.labels = f.labels;
        c.spins = f.spins;
        c.after_word.insert(f.over_word.begin(), f.over_word.end());
        c.ways = f.returns.ways;
        const Task t = task(offset, s);
        for (const uint32_t br : f.jumps) {
            const auto known = f.tables.targets.find(br);
            if (known != f.tables.targets.end()) { c.ways[br] = Way::Switch; c.switches[br] = known->second; }
            else c.ways.emplace(br, Way::Jump);
        }
        if (s.part) {                                                   // a part does not see where the frame that it takes down was made: the function that it is of does
            const auto outer = starts_.find(s.outer);
            for (auto& [at, way] : c.ways) {
                if (way != Way::ReturnOrGo || !outer->second.found) continue;
                const auto known = outer->second.found->returns.ways.find(at);
                if (known != outer->second.found->returns.ways.end() ? known->second == Way::Return : module_.code.flow(at) == Flow::Return) way = Way::Return;
            }
        }
        for (const Unresolved& u : f.tables.unresolved) {
            if (!u.read.empty()) { c.ways[u.at] = Way::Switch; c.switches[u.at] = u.read; }                         // with allow_problems: another number stops the guest
            if (!said.insert(u.at).second) continue;
            const std::string how = u.value.empty() ? "in a function that is too large to follow every way" : u.value;
            const std::string text = u.read.empty()
                ? fmt::format("{}: {:X}: a jump to a place that is worked out from something unknown, {}. Write where it can go into the options\n{}", c.name, u.at, how, lines(u))
                : fmt::format("{}: {:X}: a jump through a table, and nothing before it says how long the table is, {}. If this is all of it, write into the options\n{}", c.name, u.at, how, lines(u));
            (s.guess ? unit_.notes : unit_.problems).push_back(text);
        }
        for (const uint32_t at : f.data) if (said.insert(at).second) {
            const std::string text = fmt::format("{}: the code goes on at {:X}, which the loader or [[data]] calls data", c.name, at);
            (s.guess ? unit_.notes : unit_.problems).push_back(text);
        }
        for (const Found::Word& w : f.bad) if (!w.behind_call && module_.code.word(w.at) && said.insert(w.at).second)
            unit_.note("{}: {:08X} at {:X} is reached as code. If a call before it does not come back, name what it calls in no_return; if this is data, name it in [[data]]", c.name, module_.code.word(w.at), w.at);
        for (const uint32_t br : f.tables.unbounded) if (said.insert(br).second)
            unit_.note("{}: {:X}: nothing before this jump says how long its table is; it was read for as long as it led into the function: {} places", c.name, br, f.tables.targets.at(br).size());
        if (f.returns.astray) unit_.note("{}: it returns to some distance from its call that nothing here follows", c.name);
        if (f.returns.saves && f.returns.goes) unit_.note("{}: it puts the registers away and goes on with others: a switch of stacks. Give {:X} a function of the host that changes fibers", c.name, offset);

        // ---- where the guest comes back into the middle of it
        const auto resume = [&](uint32_t at) { if (c.contains(at) && at != c.offset) c.resumes.insert(at); };
        for (const uint32_t at : t.roots) resume(at);
        for (const uint32_t at : f.own) resume(at);
        for (const uint32_t call : f.calls) if (const int64_t to = branch_target(call, module_.code.word(call)); to >= 0 && a.returns_twice.count(uint32_t(to))) resume(return_of(f, call));
        for (const auto& [at, bytes] : f.constants) a.constants[at] = std::max(a.constants[at], bytes);
        if (!c.returns) unit_.options.no_return.insert(offset);
        a.functions.emplace(offset, std::move(c));
    }
    for (const uint64_t at : unit_.options.landing_points)
        if (std::none_of(a.functions.begin(), a.functions.end(), [&](const auto& f) { return f.second.resumes.count(uint32_t(at)); })) unit_.problem("landing_points: {:X} is in no function", at);
    for (const auto& [function, pads] : module_.pads) {
        const auto f = a.functions.find(function);
        for (const Pad& p : pads) if (f != a.functions.end() && !f->second.contains(p.at) && said.insert(p.at).second)
            unit_.problem("{}: exceptions of the calls from {:X} to {:X} land at {:X}, outside the function: nothing here can catch them there", f->second.name, p.from, p.to, p.at);
    }
    for (const auto& [offset, f] : a.functions) for (const auto& [br, to] : f.switches) if (f.ways.at(br) == Way::Switch) for (const uint32_t t : to)
        if (!f.contains(t) && !a.functions.count(t)) unit_.note("{}: {:X}: one of its places, {:X}, begins no function", f.name, br, t);
    say(a);
    return a;
}

void Finder::say(const Analysis& a) {
    const std::string& program = unit_.program.name;
    struct { size_t parts = 0, guesses = 0, words = 0, switches = 0, resumes = 0, silent = 0, spins = 0, jumps = 0, go = 0, unwound = 0, pointers = 0, addresses = 0, gaps = 0; } n;
    for (const auto& [offset, f] : a.functions) {
        const Start& s = starts_.at(offset);
        n.parts += f.part;
        n.guesses += f.guess;
        n.words += s.found->words;
        n.unwound += s.source == Source::Unwound;
        n.pointers += f.guess && s.source == Source::Pointer;
        n.addresses += f.guess && s.source == Source::Address;
        n.gaps += f.guess && s.source == Source::Gap;
        n.switches += f.switches.size();
        n.resumes += f.resumes.size();
        n.silent += !f.returns;
        n.spins += f.spins.size();
        for (const auto& [at, way] : f.ways) { n.jumps += way == Way::Jump; n.go += way == Way::Go; }
    }
    std::vector<std::string> summary;
    summary.push_back(fmt::format("{}: {} functions with {} instructions: {} from unwind tables, {} stubs, {} parts of others, {} that nothing calls ({} by pointers, {} by addresses that code makes, {} between others)",
                                  program, a.functions.size(), n.words, n.unwound, a.stubs.size(), n.parts, n.guesses, n.pointers, n.addresses, n.gaps));
    summary.push_back(fmt::format("{}: {} switches, {} jumps through pointers, {} loops that wait, {} functions that do not come back, {} that come back twice, {} returns to somewhere else, {} resume points", program,
                                  n.switches, n.jumps, n.spins, n.silent, a.returns_twice.size(), n.go, n.resumes));
    if (!rejected_.empty() || !unread_.empty())
        summary.push_back(fmt::format("{}: {} pointers name places that are no code; between the functions stand {} places with something that is no function", program, rejected_.size(), unread_.size()));
    unit_.notes.insert(unit_.notes.begin(), summary.begin(), summary.end());

    if (unit_.options.out.empty()) return;
    std::string text = fmt::format("{} problems, {} notes\n", unit_.problems.size(), unit_.notes.size());
    for (const std::string& s : unit_.problems) text += "\nproblem: " + s + "\n";
    text += "\n";
    for (const std::string& s : unit_.notes) text += "note: " + s + "\n";
    if (!rejected_.empty()) text += "\npointers to what is no function:";
    for (const uint32_t o : rejected_) text += fmt::format(" {:X}", o);
    if (!unread_.empty()) text += "\nbetween functions, and no function:";
    for (const uint32_t o : unread_) text += fmt::format(" {:X}", o);
    std::map<uint32_t, std::string> names;                              // the program's own
    for (const Function& f : unit_.program.functions) if (!f.name.empty() && f.address <= 0xFFFFFFFF) names[uint32_t(f.address)] = f.name;
    for (const auto& [offset, name] : a.stubs) names[offset] = name + " (import)";
    text += "\n\nfunction, bytes, instructions\n";
    for (const auto& [offset, f] : a.functions) {
        text += fmt::format("{} {:X}..{:X} {}", f.name, f.offset, f.offset + f.size, starts_.at(offset).found->words);
        if (const auto name = names.find(offset); name != names.end()) text += " " + name->second;
        if (f.part) text += fmt::format(" (part of {:X})", starts_.at(offset).outer);
        if (f.guess) text += " (nothing calls it)";
        if (const int64_t to = starts_.at(offset).found->through; to >= 0) text += fmt::format(" (goes to {:X})", to);
        if (!f.returns) text += " (does not come back)";
        if (a.returns_twice.count(offset)) text += " (comes back twice)";
        if (!f.resumes.empty()) text += fmt::format(" ({} resume points)", f.resumes.size());
        if (!f.switches.empty()) text += fmt::format(" ({} switches)", f.switches.size());
        text += "\n";
    }
    std::error_code code;
    std::filesystem::create_directories(unit_.options.out, code);
    const std::filesystem::path file = unit_.options.out / (program + ".analysis.txt");
    std::ifstream old(file, std::ios::binary);
    std::stringstream was;
    if (old && (was << old.rdbuf(), was.str() == text)) return;         // unchanged
    old.close();
    std::ofstream(file, std::ios::binary) << text;
}

}  // namespace nue::legacy::arm::tool::a64::find
