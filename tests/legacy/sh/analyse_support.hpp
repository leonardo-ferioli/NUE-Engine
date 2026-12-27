// For the tests of the analysis (tool_analyse*.cpp): a program from the assembler, analysed, and short ways to ask about the result. Every program is made for both processors: the same instructions, another byte order
// and another address.
#pragma once

#include "analyse/analysis.hpp"
#include "asm/assembler.hpp"
#include "nue_test.h"

#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>

namespace nue::legacy::sh::test {

using recomp::Analysis;
using recomp::Config;
using recomp::GuestFunction;
using recomp::JumpTable;
using recomp::Problems;
using recomp::SectionConfig;

constexpr Profile kBoth[] = {Profile::sh2, Profile::sh4};
constexpr uint32_t base_of(Profile p) { return p == Profile::sh4 ? 0x8C010000u : 0x06004000u; }
constexpr uint32_t kUncached = 0x20000000u;                      // what an address has more in the view that does not use the cache: 0xAC010000, 0x26004000

struct Looked {
    Program program;
    Config config;
    Problems problems;
    Analysis analysis;

    const GuestFunction* at(uint32_t address, uint32_t section = 0) const {
        for (const GuestFunction& f : analysis.functions) if (f.address == address && f.section == section) return &f;
        return nullptr;
    }
    // For a test that cannot go on without it.
    const GuestFunction& need(uint32_t address, uint32_t section = 0) const {
        static const GuestFunction none;
        const GuestFunction* f = at(address, section);
        if (!f) { ++nue_test::failures(); std::printf("  FAIL there is no function at %08X\n", unsigned(address)); print(); }
        return f ? *f : none;
    }
    const JumpTable* table(uint32_t jump) const {
        for (const GuestFunction& f : analysis.functions) for (const JumpTable& t : f.tables) if (t.jump == jump) return &t;
        return nullptr;
    }
    bool complains(uint32_t address, const char* text) const {
        for (const recomp::Problem& p : problems.list()) if (p.address == address && p.text.find(text) != std::string::npos) return true;
        return false;
    }
    void print() const {
        for (const GuestFunction& f : analysis.functions) {
            std::printf("    section %u %08X %s:", unsigned(f.section), unsigned(f.address), f.name.c_str());
            for (const recomp::Block& b : f.blocks) std::printf(" [%08X, %08X)", unsigned(b.address), unsigned(b.end));
            std::printf(" labels");
            for (uint32_t l : f.labels) std::printf(" %08X", unsigned(l));
            std::printf("\n");
        }
        for (const recomp::Problem& p : problems.list()) std::printf("    problem %08X: %s\n", unsigned(p.address), p.text.c_str());
    }
};

// What is true of every result, whatever the program: blocks are in the section and in order, every label is in a block and in the function that the run time would find, a block that does not end with a jump goes on
// somewhere, targets of tables have labels, and every byte is counted once. Null when all of it holds.
inline const char* broken(const Looked& l) {
    const std::vector<GuestFunction>& all = l.analysis.functions;
    if (l.analysis.used.size() != l.program.sections.size() || l.analysis.coverage.size() != l.program.sections.size()) return "a section is missing";
    for (size_t k = 0; k < all.size(); ++k) {
        const GuestFunction& f = all[k];
        const ProgramSection& s = l.program.sections[f.section];
        if (k && all[k - 1].section == f.section && all[k - 1].address >= f.address) return "functions out of order";
        if (k && all[k - 1].section > f.section) return "sections out of order";
        if (f.blocks.empty()) return "a function without code";
        const auto inside = [&](uint32_t a) { return std::any_of(f.blocks.begin(), f.blocks.end(), [&](const recomp::Block& b) { return a - b.address < b.end - b.address; }); };
        if (!inside(f.address)) return "a function without its first instruction";
        uint32_t before = 0;
        for (const recomp::Block& b : f.blocks) {
            if ((b.address & 1) || b.end <= b.address || b.address - s.address >= s.bytes.size() || b.end - s.address > s.bytes.size()) return "a block outside of its section";
            if (before && b.address <= before) return "blocks out of order";
            before = b.address;
            uint16_t word = 0;
            uint32_t a = b.address;
            bool leaves = false;
            while (a < b.end) {
                if (!l.program.read_half(f.section, a, &word)) return "a block that cannot be read";
                const isa::Instruction i = isa::decode(a, word, l.program.profile);
                if (!i.valid()) return "a word that is no instruction in a block";
                leaves = i.is(isa::kBranch) && !i.is(isa::kConditional) && !i.is(isa::kCall);
                a += i.is(isa::kDelayed) ? 4 : 2;
            }
            if (a != b.end) return "a block that ends in a delay slot";
            if (!leaves && !f.labels.count(b.end) && !l.at(b.end, f.section) && !f.nowhere.count(b.end)) return "a block that goes on nowhere";
        }
        for (uint32_t label : f.labels) {
            if (!inside(label)) return "a label without code";
            const GuestFunction* found = nullptr;
            for (const GuestFunction& o : all) if (o.section == f.section && o.address <= label) found = &o;
            if (!found || (found->address != label && !found->labels.count(label))) return "a label that would not be found";
        }
        for (const JumpTable& t : f.tables) for (uint32_t to : t.targets) if (!f.labels.count(to)) return "a target of a table without a label";
    }
    for (size_t s = 0; s < l.program.sections.size(); ++s) {
        const Analysis::Coverage& c = l.analysis.coverage[s];
        if (uint64_t(c.code) + c.literals + c.tables + c.unknown != l.program.sections[s].bytes.size()) return "bytes counted twice, or not at all";
        uint32_t end = 0;
        for (const ProgramRange& r : l.analysis.used[s]) {
            if (!r.size || r.address - l.program.sections[s].address + uint64_t(r.size) > l.program.sections[s].bytes.size() || (end && r.address <= end)) return "ranges out of order";
            end = r.address + r.size;
        }
    }
    for (const recomp::Problem& p : l.problems.list()) if (p.text.find("would not be found") != std::string::npos) return "a label that the analysis itself complains about";
    return nullptr;
}

inline Looked look(Program program, Config config = {}) {
    Looked l;
    l.program = std::move(program);
    l.config = std::move(config);
    l.analysis = recomp::analyse(l.program, l.config, l.problems);
    ++nue_test::checks();
    if (const char* what = broken(l)) { ++nue_test::failures(); std::printf("  FAIL %s, %s: %s\n", l.program.name.c_str(), profile_name(l.program.profile), what); l.print(); }
    return l;
}

// One section's configuration, for what a test says about it.
inline Config about(const std::string& section, SectionConfig s) {
    Config c;
    s.name = section;
    c.sections.push_back(std::move(s));
    return c;
}

// Offsets from the program's first byte, which read better than addresses.
inline std::vector<uint32_t> from(uint32_t base, std::initializer_list<uint32_t> offsets) {
    std::vector<uint32_t> out;
    for (uint32_t o : offsets) out.push_back(base + o);
    return out;
}
inline std::vector<uint32_t> labels(const GuestFunction& f) { return {f.labels.begin(), f.labels.end()}; }
inline std::vector<uint32_t> blocks(const GuestFunction& f) {
    std::vector<uint32_t> out;
    for (const recomp::Block& b : f.blocks) { out.push_back(b.address); out.push_back(b.end); }
    return out;
}
inline std::vector<uint32_t> functions(const Looked& l, uint32_t section = 0) {
    std::vector<uint32_t> out;
    for (const GuestFunction& f : l.analysis.functions) if (f.section == section) out.push_back(f.address);
    return out;
}
inline std::vector<uint32_t> ranges(const std::vector<ProgramRange>& list) {
    std::vector<uint32_t> out;
    for (const ProgramRange& r : list) { out.push_back(r.address); out.push_back(r.address + r.size); }
    return out;
}
inline uint32_t target_of(const GuestFunction& f, uint32_t jump) {
    const auto at = f.targets.find(jump);
    return at == f.targets.end() ? 0 : at->second;
}

inline bool same_numbers(const std::vector<uint32_t>& got, const std::vector<uint32_t>& expected) {
    if (got == expected) return true;
    std::printf("    got     ");
    for (uint32_t v : got) std::printf(" %08X", unsigned(v));
    std::printf("\n    expected");
    for (uint32_t v : expected) std::printf(" %08X", unsigned(v));
    std::printf("\n");
    return false;
}
#define CHECK_LIST(got, expected) CHECK(::nue::legacy::sh::test::same_numbers(got, expected))
#define CHECK_CLEAN(looked) \
    do { ++nue_test::checks(); if (!(looked).problems.list().empty()) { ++nue_test::failures(); std::printf("  FAIL %s:%d: problems\n", __FILE__, __LINE__); (looked).print(); } } while (0)

}  // namespace nue::legacy::sh::test
