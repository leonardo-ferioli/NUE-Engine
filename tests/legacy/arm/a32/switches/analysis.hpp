// For the tests of the analysis: a program from an assembler, analysed, and questions about the answer.
#pragma once
#include "a32/analyse/function.hpp"
#include "a32_asm.hpp"
#include "nue_test.h"

#include <algorithm>
#include <memory>

namespace analysis_test {
using namespace arm_test;
using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a32::Way;

constexpr uint32_t kBase = 0x08000000;

inline Program program(A32Asm& a, Isa isa, uint32_t base = kBase) {
    Program p;
    p.name = "test";
    p.isa = isa;
    Segment s;
    s.name = "code";
    s.address = base;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

struct Found {
    Unit unit;
    a32::Analysis analysis;
    const a32::CodeFunction* at(uint32_t key) const { return analysis.find(key); }
    const a32::Site* site(uint32_t key, uint32_t pc) const {
        const a32::CodeFunction* const f = at(key);
        if (!f) return nullptr;
        const auto it = f->sites.find(pc);
        return it == f->sites.end() ? nullptr : &it->second;
    }
    Way way(uint32_t key, uint32_t pc) const { const a32::Site* const s = site(key, pc); return s ? s->way : Way(99); }
    uint32_t target(uint32_t key, uint32_t pc) const { const a32::Site* const s = site(key, pc); return s ? s->target : 0; }
    bool has(uint32_t key, uint32_t pc) const { const a32::CodeFunction* const f = at(key); return f && f->code.count(pc); }           // is the instruction part of the function?
    std::vector<uint32_t> landings(uint32_t key) const { const a32::CodeFunction* const f = at(key); return f ? std::vector<uint32_t>(f->landings.begin(), f->landings.end()) : std::vector<uint32_t>(); }
    bool says(const std::vector<std::string>& texts, const std::string& what) const { return std::any_of(texts.begin(), texts.end(), [&](const std::string& t) { return t.find(what) != std::string::npos; }); }
    bool problem(const std::string& what) const { return says(unit.problems, what); }
    bool note(const std::string& what) const { return says(unit.notes, what); }
    bool clean() const {                                                    // no problem, and if there is one, which
        for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
        return unit.problems.empty();
    }
};

inline Found analysed(Program p, Options options = {}) {
    Found f;
    f.unit.program = std::move(p);
    f.unit.options = std::move(options);
    const a32::Image image(f.unit.program);
    f.analysis = a32::analyse(f.unit, image);
    return f;
}
inline Found analysed(A32Asm& a, Isa isa, std::initializer_list<uint32_t> entries, Options options = {}) {
    for (const uint32_t e : entries) options.entries.insert(e);
    return analysed(program(a, isa), std::move(options));
}
inline std::string hex(uint32_t v) { char text[16]; std::snprintf(text, sizeof text, "%08X", v); return text; }

}  // namespace analysis_test
