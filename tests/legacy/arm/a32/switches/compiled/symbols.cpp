// What a real compiler makes of program.cpp, analysed from the address of `run` alone and held against the compiler's own symbols: no data is taken for code, no code is missed.
#include "a32/analyse/function.hpp"
#include "a32/switches/compiled/elf.hpp"
#include "compiled_names.h"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::arm::tool;

// The compiler's function around an address, as the symbols have it: for whoever reads the log of a failure.
static void show(const compiled_test::Compiled& c, const a32::Image& image, uint32_t address) {
    static std::set<std::string> shown;                                 // by program and function
    for (const compiled_test::Truth::Function& f : c.truth.functions) {
        const uint32_t start = f.key & ~1u;
        if (address < start || address >= start + f.size || shown.size() >= 12 || !shown.insert(c.program.name + f.name).second) continue;
        std::printf("  %s, %08X to %08X:\n", f.name.c_str(), start, start + f.size);
        for (uint32_t pc = start; pc < start + f.size;) {
            const char kind = c.truth.at(pc);
            if (kind == 'd') { std::printf("    %08X data %04X\n", pc, image.read(pc, 2)); pc += 2; continue; }
            const a32::Instr i = image.instruction(pc | uint32_t(kind == 't'));
            std::printf("    %08X %s\n", pc, a32::format(i).c_str());
            pc = i.end();
        }
    }
}

static void against_the_symbols(const compiled_test::Compiled& c) {
    Unit unit;
    unit.program = c.program;
    const a32::Image image(unit.program);
    const a32::Analysis found = a32::analyse(unit, image);
    for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
    CHECK(unit.problems.empty());
    for (const auto& [key, f] : found.functions) for (const std::string& p : unit.problems) if (p.rfind(f.name + ":", 0) == 0) { show(c, image, key & ~1u); break; }
    std::set<uint32_t> code;                                            // keys of instructions
    size_t wrong = 0;
    for (const auto& [key, f] : found.functions) for (const auto& [pc, i] : f.code) {
        code.insert(pc | (key & 1));
        const char kind = c.truth.at(pc);
        if (kind == (key & 1 ? 't' : 'a')) continue;
        if (++wrong > 5) continue;
        std::printf("  %08X in %s is %s\n", pc, f.name.c_str(), kind == 'd' ? "data" : "of the other state");
        show(c, image, key & ~1u);
    }
    CHECK_EQ(wrong, size_t(0));
    size_t missing = 0;
    for (const compiled_test::Truth::Function& f : c.truth.functions) {
        if (code.count(f.key)) continue;                                // a function that only one other jumps to may be a part of that one
        ++missing;
        std::printf("  %s at %08X was not found\n", f.name.c_str(), f.key);
    }
    CHECK_EQ(missing, size_t(0));
    size_t covered = 0, all = 0;
    for (const nue::legacy::arm::Segment& s : c.program.segments) if (s.execute) for (uint32_t at = uint32_t(s.address); at < s.address + s.bytes.size(); at += 2) {
        const char kind = c.truth.at(at);
        if (kind == 'd') continue;
        // mov r8, r8 in front of what has to be aligned; what stands behind the `bx pc` of a veneer; and what the linker puts between functions, which belongs to none
        const bool filler = (kind == 't' && (image.read(at, 2) == 0x46C0 || image.read(at, 2) == 0 || image.read(at - 2, 2) == 0x4778)) ||
                            std::none_of(c.truth.functions.begin(), c.truth.functions.end(), [&](const compiled_test::Truth::Function& f) { return at - (f.key & ~1u) < f.size; });
        const bool found_it = kind == 'a' ? code.count(at & ~3u) != 0 : code.count(at | 1) || (code.count((at - 2) | 1) && image.instruction((at - 2) | 1).size == 4);
        if (filler && !found_it) continue;
        ++all;
        covered += found_it;
        if (!found_it) std::printf("  %08X (%04X) is code that nobody found\n", at, image.read(at, 2));
    }
    size_t switches = 0, guessed = 0;
    for (const auto& [key, f] : found.functions) { guessed += f.guess; for (const auto& [pc, site] : f.sites) switches += site.way == a32::Way::Switch; }
    std::printf("  %zu functions (%zu by pointers), %zu switches, %zu of %zu halfwords of code\n", found.functions.size(), guessed, switches, covered, all);
    CHECK_EQ(covered, all);
    CHECK(switches >= 3);
}

int main() {
    for (const char* const name : {COMPILED_NAMES}) {
        std::printf("%s\n", name);
        compiled_test::Compiled c;
        std::string error;
        const bool read = compiled_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error);
        CHECK(read);
        if (!read) { std::printf("  %s\n", error.c_str()); continue; }
        c.program.name = name;
        c.program.isa = compiled_test::isa_of(name);
        against_the_symbols(c);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
