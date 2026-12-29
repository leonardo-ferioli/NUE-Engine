// For the tests of the 64-bit analysis: a module, analysed, and questions about the answer.
#pragma once
#include "a64/analyse/function.hpp"
#include "a64/switches/builder.hpp"
#include "nue_test.h"

namespace a64_test {
using namespace nue::legacy::arm::tool;
using a64::Way;
using Set = std::set<uint32_t>;

struct Found {
    Unit unit;
    a64::Analysis analysis;
    const a64::CodeFunction* at(uint32_t f) const { return analysis.find(f); }
    bool has(uint32_t f) const { return at(f) != nullptr; }
    Way way(uint32_t f, uint32_t o) const { const a64::CodeFunction* const c = at(f); if (!c) return Way(99); const auto it = c->ways.find(o); return it == c->ways.end() ? Way(99) : it->second; }
    Set targets(uint32_t f, uint32_t br) const { const a64::CodeFunction* const c = at(f); if (!c) return {}; const auto it = c->switches.find(br); return it == c->switches.end() ? Set() : it->second; }
    uint32_t size(uint32_t f) const { const a64::CodeFunction* const c = at(f); return c ? c->size : 0; }
    Set resumes(uint32_t f) const { const a64::CodeFunction* const c = at(f); return c ? c->resumes : Set(); }
    Set starts() const { Set out; for (const auto& [o, f] : analysis.functions) out.insert(o); return out; }
    static bool says(const std::vector<std::string>& texts, const std::string& what) { return std::any_of(texts.begin(), texts.end(), [&](const std::string& t) { return t.find(what) != std::string::npos; }); }
    bool problem(const std::string& what) const { return says(unit.problems, what); }
    bool note(const std::string& what) const { return says(unit.notes, what); }
    bool clean() const {                                        // no problem, and if there is one, which
        for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
        return unit.problems.empty();
    }
};
inline Found analysed(Program p, Options options = {}) {
    Found f;
    f.unit.program = std::move(p);
    f.unit.options = std::move(options);
    const a64::Image image(f.unit.program);
    f.analysis = a64::analyse(f.unit, image);
    return f;
}

// Sets of places, with what is different when they are not the same.
inline bool same(const Set& found, const Set& expected) {
    for (const uint32_t o : found) if (!expected.count(o)) std::printf("  %X was not expected\n", o);
    for (const uint32_t o : expected) if (!found.count(o)) std::printf("  %X is missing\n", o);
    return found == expected;
}
inline Set places(const Guest& g, const std::vector<std::string>& names) { Set out; for (const std::string& n : names) out.insert(g.offset(n)); return out; }

}  // namespace a64_test
