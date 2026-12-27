// What the tests of the analysis share: running it on an assembled program, looking at the result, and a program with a function of every kind.
#pragma once

#include "analyse/analysis.hpp"
#include "asm/assembler.hpp"
#include "nue_test.h"

#include <algorithm>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

using namespace nue::legacy::mips::recomp;

inline constexpr Profile kProfiles[] = {Profile::r3000a, Profile::iop, Profile::vr4300, Profile::r5900, Profile::allegrex};

struct Result {
    Analysis analysis;
    std::vector<Problem> problems;

    const GuestFunction* function(uint32_t address, uint32_t section = 0) const {
        for (const GuestFunction& g : analysis.functions) if (g.address == address && g.section == section) return &g;
        return nullptr;
    }
    size_t index(uint32_t address, uint32_t section) const { return size_t(function(address, section) - analysis.functions.data()); }
    uint32_t size(uint32_t address, uint32_t section = 0) const { const GuestFunction* g = function(address, section); return g ? g->size : 0; }
    bool complains(uint32_t address) const { return std::any_of(problems.begin(), problems.end(), [&](const Problem& p) { return p.address == address; }); }
};

inline Result run_analysis(const Program& program, const Config& config = {}) {
    Problems problems;
    Result r;
    r.analysis = analyse(program, config, problems);
    r.problems = problems.list();
    return r;
}

// As a game is sold: bytes, the entry point and nothing else.
inline Program stripped(Program p) {
    p.symbols.clear();
    p.relocations.clear();
    return p;
}

inline bool same_ranges(const std::vector<Range>& a, const std::vector<Range>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Range& x, const Range& y) { return x.address == y.address && x.size == y.size; });
}

// Prints the first difference.
inline bool same(const Analysis& a, const Analysis& b) {
    if (a.functions.size() != b.functions.size()) { std::printf("  %zu functions and %zu\n", a.functions.size(), b.functions.size()); return false; }
    for (size_t n = 0; n < a.functions.size(); ++n) {
        const GuestFunction& x = a.functions[n];
        const GuestFunction& y = b.functions[n];
        bool equal = x.section == y.section && x.address == y.address && x.size == y.size && x.labels == y.labels && x.pointer_jumps == y.pointer_jumps && x.returns == y.returns
            && x.leaves_by_pointer == y.leaves_by_pointer && same_ranges(x.unreached, y.unreached) && x.tables.size() == y.tables.size();
        for (size_t t = 0; equal && t < x.tables.size(); ++t) equal = x.tables[t].jump == y.tables[t].jump && x.tables[t].targets == y.tables[t].targets;
        if (equal) continue;
        std::printf("  %08X (0x%X bytes, %zu labels, %zu tables) and %08X (0x%X bytes, %zu labels, %zu tables)\n", unsigned(x.address), unsigned(x.size), x.labels.size(), x.tables.size(), unsigned(y.address),
                    unsigned(y.size), y.labels.size(), y.tables.size());
        return false;
    }
    return true;
}

// The functions are those that the assembler was told about, no more and no fewer.
inline bool as_assembled(const Result& r, const Program& assembled) {
    size_t expected = 0;
    bool good = true;
    for (const ProgramSymbol& s : assembled.symbols) {
        if (s.kind != SymbolKind::function) continue;
        ++expected;
        const uint32_t address = assembled.sections[s.section].address + s.offset;
        if (r.size(address, s.section) == s.size) continue;
        std::printf("  %s at %08X has 0x%X bytes, found 0x%X\n", s.name.c_str(), unsigned(address), unsigned(s.size), unsigned(r.size(address, s.section)));
        good = false;
    }
    if (r.analysis.functions.size() != expected) {
        std::printf("  %zu functions, found %zu:", expected, r.analysis.functions.size());
        for (const GuestFunction& g : r.analysis.functions) std::printf(" %08X", unsigned(g.address));
        std::printf("\n");
        good = false;
    }
    for (const Problem& p : r.problems) std::printf("  problem %08X: %s\n", unsigned(p.address), p.text.c_str());
    return good && r.problems.empty();
}

// One image, code and data together as a PlayStation executable has them. main calls leaf and pick; it hands over the address of callback; handler_a and handler_b are only in an array; nobody mentions
// lonely.
struct Everything {
    Program program;
    uint32_t jump = 0, table = 0, data = 0;
    std::vector<uint32_t> targets;
};

inline Everything everything(Profile profile) {
    Everything out;
    Assembler a(0x80010000, big_endian(profile));
    const auto leaf = a.label(), pick = a.label(), callback = a.label(), handler_a = a.label(), handler_b = a.label(), table = a.label(), handlers = a.label();

    a.function("main");
    a.addiu(sp, sp, -24);
    a.sw(ra, 20, sp);
    a.sw(s0, 16, sp);
    a.la(a0, callback);
    a.jal(leaf);
    a.nop();
    a.addiu(s0, zero, 3);
    const auto loop = a.bound();
    a.jal(pick);
    a.move(a0, s0);
    a.addiu(s0, s0, -1);
    a.bne(s0, zero, loop);
    a.nop();
    a.la(v0, handlers);
    a.lw(v0, 4, v0);
    a.nop();
    a.jalr(v0);
    a.nop();
    a.lw(ra, 20, sp);
    a.lw(s0, 16, sp);
    a.jr(ra);
    a.addiu(sp, sp, 24);

    a.function("leaf");
    a.bind(leaf);
    const auto skip = a.label();
    a.blez(a0, skip);
    a.move(v0, zero);
    a.addiu(v0, a0, 1);
    a.bind(skip);
    a.jr(ra);
    a.nop();

    a.function("pick");
    a.bind(pick);
    const auto otherwise = a.label(), done = a.label();
    const Assembler::Label cases[3] = {a.label(), a.label(), a.label()};
    a.sltiu(at, a0, 4);
    a.beq(at, zero, otherwise);
    a.sll(t0, a0, 2);
    a.lui_high(at, table);
    a.addu(at, at, t0);
    a.lw_low(t0, table, at);
    a.nop();
    out.jump = a.here();
    a.jr(t0);
    a.nop();
    for (int n = 0; n < 3; ++n) {
        a.bind(cases[n]);
        out.targets.push_back(a.here());
        a.addiu(v0, a0, 100 * n);
        a.j(done);
        a.nop();
    }
    a.bind(otherwise);
    a.addiu(v0, zero, -1);
    a.bind(done);
    a.jr(ra);
    a.nop();

    a.function("callback");
    a.bind(callback);
    a.addiu(sp, sp, -24);
    a.sw(ra, 16, sp);
    a.jal(leaf);
    a.addiu(a0, zero, 7);
    a.lw(ra, 16, sp);
    a.nop();
    a.jr(ra);
    a.addiu(sp, sp, 24);

    a.function("handler_a");
    a.bind(handler_a);
    a.addiu(v0, zero, 1);
    a.jr(ra);
    a.nop();

    a.function("handler_b");
    a.bind(handler_b);
    a.jr(ra);
    a.addiu(v0, zero, 2);

    a.function("lonely");
    a.addiu(sp, sp, -32);
    a.sw(ra, 28, sp);
    a.jal(leaf);
    a.move(a0, a1);
    a.lw(ra, 28, sp);
    a.addiu(v0, v0, 5);
    a.jr(ra);
    a.addiu(sp, sp, 32);
    a.end_function();

    out.data = a.here();
    a.bind(table);
    out.table = a.here();
    a.pointer(cases[0]);
    a.pointer(cases[2]);
    a.pointer(cases[0]);
    a.pointer(cases[1]);
    std::swap(out.targets[1], out.targets[2]);                             // in the order in which the table names them
    a.bind(handlers);
    a.pointer(handler_a);
    a.pointer(handler_b);
    a.text("words between the numbers");
    a.align(4);
    a.word(0x3F800000);
    a.word(0x00000001);
    a.word(0xFFFFFFFF);
    out.program = a.program(profile, "everything");
    return out;
}

// The same program with its data in a section of its own, that nobody runs.
inline Program with_data_apart(const Everything& e) {
    Program p = e.program;
    ProgramSection& text = p.sections[0];
    ProgramSection data;
    const uint32_t code = e.data - text.address;
    data.name = ".data";
    data.address = e.data;
    data.size = text.size - code;
    data.bytes.assign(text.bytes.begin() + ptrdiff_t(code), text.bytes.end());
    data.writable = true;
    text.bytes.resize(code);
    text.size = code;
    text.writable = false;
    p.sections.push_back(std::move(data));
    for (ProgramRelocation& r : p.relocations) {
        if (r.offset >= code) { r.section = 1; r.offset -= code; }
        if (r.target_offset >= code) { r.target_section = 1; r.target_offset -= code; }
    }
    return p;
}

}  // namespace nue::legacy::mips::test
