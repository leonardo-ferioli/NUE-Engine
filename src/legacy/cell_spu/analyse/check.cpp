// What the translation cannot do faithfully. In code that is certain it is a problem, and the tool fails. In code that is only likely it may as well be data that looked like
// code, so it is a note; there the generated code asks the host, or leaves the place to the interpreter.
#include "analyse/analysis.hpp"
#include "analyse/flow.hpp"

#include <cstdio>

namespace nue::legacy::cell_spu::tool {

void check(Unit& u) {
    char text[160];
    const auto say = [&](uint32_t at) { (u.sure[at / 4] ? u.problems : u.notes).push_back(text); };
    for (uint32_t w = 0; w < kWords; ++w) {
        if (!u.code[w]) continue;
        const uint32_t at = w * 4;
        const isa::Insn n = u.insn(at);
        const Flow f = flow(u, n, at);
        if (f == Flow::Illegal) {
            std::snprintf(text, sizeof text, "%05X: no instruction: %s", unsigned(at), n.op == isa::Op::illegal ? isa::text(n, at).c_str() + 6 : isa::text(n, at).c_str());
            say(at);
            continue;
        }
        if (has_target(f)) {
            const uint32_t to = isa::target(n, at);
            if (!leads_away(u, n, at) && !(u.program.holds(to) && u.code[to / 4])) {
                std::snprintf(text, sizeof text, "%05X: a %s to %05X, where the program has no code", unsigned(at), f == Flow::Call ? "call" : "branch", unsigned(to));
                say(at);
            }
        }
        bool on = false;
        each_way(u, at, n, [&](uint32_t to) { on = on || (to == next(at) && !has_target(f)) || (to == next(at) && f == Flow::Branch); });
        if (on && !(u.program.holds(next(at)) && u.code[next(at) / 4])) {
            std::snprintf(text, sizeof text, "%05X: the code runs on to %05X, where the program has none", unsigned(at), unsigned(next(at)));
            say(at);
        }
    }
    size_t places = u.functions.size();
    for (const auto& [start, f] : u.functions) places += f.entries.size();
    if (places > 0xFFFF) u.problems.push_back(std::to_string(places) + " places can be entered, and run() has numbers for 65535: loop_checks = false makes them fewer");
    uint32_t missing = 0;
    for (uint32_t at = u.begin; at < u.end; at += 4) missing += u.program.holds(at) ? 0 : 4;
    if (missing) {
        std::snprintf(text, sizeof text, "%u bytes between %05X and %05X are not in the file. They belong to the image: as soon as the program writes there, the image does not count any more",
                      unsigned(missing), unsigned(u.begin), unsigned(u.end));
        u.notes.push_back(text);
    }
}

// run() uses an image while the local store holds all of its bytes. A variable between two functions is one of them.
void check_stores(Unit& u, const std::map<uint32_t, uint32_t>& stores) {
    char text[160];
    for (const auto& [at, to] : stores) {
        if (to + 16 <= u.begin || to >= u.end || !u.code[at / 4]) continue;
        std::snprintf(text, sizeof text, "%05X: writes to %05X, inside of the image. Once that has happened, and something looks, the image does not count any more", unsigned(at), unsigned(to));
        u.notes.push_back(text);
    }
}

}  // namespace nue::legacy::cell_spu::tool
