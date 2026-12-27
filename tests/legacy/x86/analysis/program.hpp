// A program that a test of the analysis writes: code and data that name each other by labels, and exact lists of what has to be found in them.
#pragma once
#include "legacy/x86/analysis/pieces.hpp"
#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace analysis_test {
using namespace nue::legacy::x86::tool;

using Parts = std::initializer_list<std::pair<const char*, const char*>>;       // from one label up to another

struct Made {
    Asm code{0x11000}, data{0x30000};
    bool constant = false;                                                      // the data cannot be written to
    Unit unit;

    // Joins the labels of the two sections and makes the program of them.
    void link(const std::string& entry = "main") {
        code.labels.insert(data.labels.begin(), data.labels.end());
        data.labels.insert(code.labels.begin(), code.labels.end());
        unit.program.name = "t";
        unit.program.entry = code.at(entry);
        unit.program.sections.push_back({".text", code.base, uint32_t(code.finish().size()), true, false, code.out});
        if (!data.out.empty()) unit.program.sections.push_back({".data", data.base, uint32_t(data.finish().size()), false, !constant, data.out});
    }
    void analyse(const std::string& entry = "main") {
        link(entry);
        unit.decoder = std::make_unique<Decoder>(unit.program);
        find_functions(unit);
    }
    uint32_t at(const char* label) const { return code.at(label); }
    std::string name(uint32_t address) const {
        for (const auto& [text, place] : code.labels) if (place == address) return text;
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%08X", unsigned(address));
        return buffer;
    }

    // ---- exact comparisons, which say what differs
    bool same(const char* what, const std::vector<uint32_t>& got, const std::vector<uint32_t>& want) const {
        if (got == want) return true;
        std::printf("  %s:", what);
        for (const uint32_t a : got) std::printf(" %s", name(a).c_str());
        std::printf("\n    not:");
        for (const uint32_t a : want) std::printf(" %s", name(a).c_str());
        std::printf("\n");
        return false;
    }
    std::vector<uint32_t> all(Names labels) const {
        std::vector<uint32_t> v;
        for (const char* l : labels) v.push_back(at(l));
        return v;
    }
    // Every function there is, and why.
    bool functions(std::initializer_list<std::pair<const char*, Start>> want) const {
        std::vector<std::pair<uint32_t, Start>> w, got;
        for (const auto& [label, start] : want) w.emplace_back(at(label), start);
        for (const auto& [address, f] : unit.functions) got.emplace_back(address, f.start);
        std::sort(w.begin(), w.end());
        if (w == got) return true;
        std::printf("  functions:");
        for (const auto& [address, start] : got) std::printf(" %s (%s)", name(address).c_str(), start_name(start));
        std::printf("\n");
        return false;
    }
    bool has(const char* label) const { return unit.functions.contains(at(label)); }
    // The function is every instruction of these parts of the text, and no other.
    bool body(const char* function, Parts parts) const {
        const Function* f = unit.function_at(at(function));
        if (!f) { std::printf("  there is no function %s\n", function); return false; }
        std::vector<uint32_t> want;
        for (const auto& [begin, end] : parts)
            for (uint32_t a = at(begin); a < at(end);) {
                const Insn i = unit.decoder->at(a);
                want.push_back(a);
                a += i.valid ? i.d.length : 1;
            }
        std::sort(want.begin(), want.end());
        return same(function, f->code, want);
    }
    bool table(const char* jump, Names targets, Parts bytes, bool bounded) const {
        const auto t = unit.jump_tables.find(at(jump));
        if (t == unit.jump_tables.end()) { std::printf("  no table at %s\n", jump); return false; }
        std::vector<uint32_t> got, want;
        for (const auto& [begin, end] : t->second.bytes) { got.push_back(begin); got.push_back(end); }
        for (const auto& [begin, end] : bytes) { want.push_back(at(begin)); want.push_back(at(end)); }
        const bool places = same("targets", t->second.targets, all(targets)), read = same("bytes", got, want);
        if (t->second.bounded != bounded) std::printf("  the end of the table is %s\n", bounded ? "guessed" : "proven");
        return places && read && t->second.bounded == bounded;
    }
    std::string text(const char* function) { return translate(unit, unit.functions.at(at(function))); }
    bool says(const char* function, const char* what) { return text(function).find(what) != std::string::npos; }
    // Everything that was found can be translated.
    bool translates() {
        for (const auto& [address, f] : unit.functions) translate(unit, f);
        for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
        return unit.problems.empty();
    }
};

}  // namespace analysis_test
