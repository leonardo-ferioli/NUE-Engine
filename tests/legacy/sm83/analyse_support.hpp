// What the tests of the analysis share: a cartridge written as text, what was found in it, and what should have been, instruction by instruction. The places are counted by hand or named by labels; nothing in the
// expected sets comes from the analysis.
#pragma once

#include "analyse/analysis.hpp"
#include "asm/assembler.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::sm83::test {

class Analysed {
public:
    // `type`: the byte at 0147, which says what the mapper is. 0 with more than two banks: one register at 2000-2FFF.
    explicit Analysed(const std::string& source, unsigned banks = 4, uint8_t type = 0) : assembler_(banks) {
        assembler_.assemble(source);
        config.name = "analysed";
        config.rom = assembler_.rom();
        config.rom[0x147] = type;
    }
    recomp::Config config;
    recomp::Analysis analysis;
    recomp::Problems problems;

    void look() {
        problems = {};
        analysis = recomp::analyse(config, problems);
    }

    // `place`: a label, or a number that begins with a digit.
    recomp::Location at(uint16_t bank, const std::string& place) const { return recomp::at(bank, address(place)); }

    // Every instruction from one place up to another, one behind the other, is code.
    void expect(uint16_t bank, const std::string& from, const std::string& to) {
        for (unsigned a = address(from); a < address(to);) {
            const recomp::Location l = recomp::at(bank, uint16_t(a));
            expected_.insert(l);
            a += instruction(l).length;
        }
    }
    // Nothing is missing, and nothing else was found.
    bool exact() const {
        bool good = true;
        for (const recomp::Location& l : expected_) if (!analysis.code.count(l)) good = tell("not found", l);
        for (const auto& [l, site] : analysis.code) if (!expected_.count(l)) good = tell("no code", l);
        for (const auto& [l, site] : analysis.code) if (site.instruction.address != l.address || (l.window == 0 ? l.address >= 0x4000 : l.address < 0x4000)) good = tell("wrong place", l);
        return good;
    }
    bool code(uint16_t bank, const std::string& place) const { return analysis.code.count(at(bank, place)) != 0; }
    bool found(uint16_t bank, const std::string& place, recomp::Found how) const {
        const auto i = analysis.code.find(at(bank, place));
        if (i != analysis.code.end() && i->second.found == how) return true;
        std::printf("  %02X:%s was found by %d\n", bank, place.c_str(), i == analysis.code.end() ? -1 : int(i->second.found));
        return false;
    }

    using Places = std::vector<std::pair<uint16_t, std::string>>;
    // Exactly these are left to the run loop.
    bool open(const Places& places) const {
        std::set<recomp::Location> want, have;
        for (const auto& [bank, place] : places) want.insert(at(bank, place));
        for (const recomp::Unresolved& u : analysis.unresolved) have.insert(u.where);
        if (want == have && have.size() == analysis.unresolved.size()) return true;
        for (const recomp::Unresolved& u : analysis.unresolved) std::printf("  open: %02X:%04X %s\n", u.where.bank, u.where.address, u.why.c_str());
        return false;
    }
    bool table(uint16_t bank, const std::string& place, unsigned entries) const {
        for (const recomp::TableFound& t : analysis.tables) if (t.where == at(bank, place) && t.entries == entries) return true;
        for (const recomp::TableFound& t : analysis.tables) std::printf("  table: %02X:%04X, %u entries\n", t.where.bank, t.where.address, t.entries);
        return false;
    }
    // A problem at a place, with a certain text in it.
    bool problem(uint16_t bank, const std::string& place, const std::string& text) const {
        for (const recomp::Problem& p : problems.list()) if (p.where == at(bank, place) && p.text.find(text) != std::string::npos) return true;
        for (const recomp::Problem& p : problems.list()) std::printf("  problem: %02X:%04X %s\n", p.where.bank, p.where.address, p.text.c_str());
        return false;
    }
    // Problems other than that the program is too short for one, which most of these are.
    unsigned problems_but_length() const {
        unsigned n = 0;
        for (const recomp::Problem& p : problems.list()) n += p.text.compare(0, 5, "only ") != 0;
        return n;
    }

private:
    uint16_t address(const std::string& place) const {
        return std::isdigit(static_cast<unsigned char>(place[0])) ? uint16_t(std::strtoul(place.c_str(), nullptr, 16)) : assembler_.label(place);
    }
    isa::Instruction instruction(const recomp::Location& l) const {
        uint8_t bytes[3] = {};
        for (size_t n = 0; n < 3 && l.offset() + n < config.rom.size(); ++n) bytes[n] = config.rom[l.offset() + n];
        return isa::decode(l.address, bytes);
    }
    bool tell(const char* what, const recomp::Location& l) const {
        std::printf("  %s: %02X:%04X %s\n", what, l.bank, l.address, instruction(l).text().c_str());
        return false;
    }

    Assembler assembler_;
    std::set<recomp::Location> expected_;
};

}  // namespace nue::legacy::sm83::test
