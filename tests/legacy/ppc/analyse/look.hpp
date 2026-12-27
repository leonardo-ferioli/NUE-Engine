// A program through the analysis, and what the tests ask of the result.
#pragma once
#include "analyse/analysis.hpp"
#include "analyse/listing.hpp"
#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

// `u` may have options and imports already. The notes of the analysis come back.
inline std::vector<std::string> analysed(tool::Unit& u, const Program& p) {
    u.program = p;
    u.cpu = &tool::profile(p.cpu);
    for (const Import& i : u.program.imports) if (!i.data) u.imports[i.address] = &i;
    std::vector<std::string> notes = tool::analyse(u);
    for (const std::string& note : notes) std::printf("  note: %s\n", note.c_str());
    return notes;
}
// Whether the rest of the recompiler takes it: no branch without a target, nothing that is no instruction.
inline bool translates(tool::Unit& u) {
    tool::settle_functions(u);
    for (const auto& [address, f] : u.functions) tool::translate(u, f);
    for (const std::string& problem : u.problems) std::printf("  %s\n", problem.c_str());
    return u.problems.empty();
}
inline std::string hex(uint32_t v) { char s[16]; std::snprintf(s, sizeof s, "%08X", v); return s; }

// The functions as text: "80003100+28 80003140+8flat". The first difference is easy to see.
inline std::string text(const tool::Unit& u) {
    std::string s;
    for (const auto& [address, f] : u.functions) {
        s += (s.empty() ? "" : " ") + hex(address) + "+" + std::to_string(f.size) + (f.flat ? "flat" : "");
        for (const uint32_t e : f.entries) s += ":" + hex(e);
    }
    return s;
}
struct Expected { std::string start, end; bool flat = false; std::vector<std::string> entries = {}; };       // labels; "" as the end: of the function's last block
inline std::string text(const Listing& l, const std::vector<Expected>& functions) {
    std::map<uint32_t, std::string> in_order;
    for (const Expected& e : functions) {
        const uint32_t start = l[e.start], end = e.end.empty() ? l.end(e.start) : l[e.end];
        std::string s = hex(start) + "+" + std::to_string(end - start) + (e.flat ? "flat" : "");
        for (const std::string& entry : e.entries) s += ":" + hex(l[entry]);
        in_order[start] = s;
    }
    std::string s;
    for (const auto& [start, one] : in_order) s += (s.empty() ? "" : " ") + one;
    return s;
}
// That the program has these functions and no others.
#define CHECK_FUNCTIONS(unit, listing, ...) \
    do { const std::string is_ = text(unit), wanted_ = text(listing, std::vector<Expected>__VA_ARGS__); CHECK_STR(is_.c_str(), wanted_.c_str()); } while (0)

}  // namespace nue::legacy::ppc::test
