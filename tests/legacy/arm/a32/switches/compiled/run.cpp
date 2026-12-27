// What a real compiler makes of program.cpp: held against the compiler's own symbols, then recompiled and run beside the same source compiled for this machine.
#include "a32/analyse/function.hpp"
#include "a32/switches/compiled/elf.hpp"
#include "a32/switches/machine.hpp"
#include "compiled_headers.h"
#include "compiled_names.h"

#include <set>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

namespace host {
#include "a32/switches/compiled/program.cpp"
}

static void against_the_symbols(const compiled_test::Compiled& c) {
    using namespace nue::legacy::arm::tool;
    Unit unit;
    unit.program = c.program;
    const a32::Image image(unit.program);
    const a32::Analysis found = a32::analyse(unit, image);
    for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
    CHECK(unit.problems.empty());
    std::set<uint32_t> code;                                            // keys of instructions
    size_t wrong = 0;
    for (const auto& [key, f] : found.functions) for (const auto& [pc, i] : f.code) {
        code.insert(pc | (key & 1));
        const char kind = c.truth.at(pc);
        if (kind == (key & 1 ? 't' : 'a')) continue;
        if (++wrong <= 5) std::printf("  %08X in %s is %s\n", pc, f.name.c_str(), kind == 'd' ? "data" : "of the other state");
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
        ++all;
        covered += kind == 'a' ? code.count(at & ~3u) : code.count(at | 1) || (code.count((at - 2) | 1) && image.instruction((at - 2) | 1).size == 4);
    }
    size_t switches = 0, guessed = 0;
    for (const auto& [key, f] : found.functions) { guessed += f.guess; for (const auto& [pc, site] : f.sites) switches += site.way == a32::Way::Switch; }
    std::printf("  %zu functions (%zu by pointers), %zu switches, %zu of %zu halfwords of code\n", found.functions.size(), guessed, switches, covered, all);
    CHECK(covered * 100 >= all * 99);                                   // the rest is filler between functions
    CHECK(switches >= 3);
}

static void run(const char* name, const nue::legacy::arm::A32Module& module) {
    std::printf("%s\n", name);
    compiled_test::Compiled c;
    std::string error;
    const bool read = compiled_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error);
    CHECK(read);
    if (!read) return void(std::printf("  %s\n", error.c_str()));
    c.program.name = name;
    c.program.isa = module.isa;
    against_the_symbols(c);

    guest_test::Machine m(c.program, module);
    host::g_trace = host::g_count = 0;                                  // both start from nothing
    host::g_callback = nullptr;
    host::g_shape.size = 3;
    host::g_square.size = 5;
    host::g_star.size = 7;
    uint32_t seed = 1;
    int bad = 0;
    for (int round = 0; round < 60 && bad < 5; ++round) for (uint32_t which = 0; which < host::kTests; ++which) {
        seed = seed * 1664525 + 1013904223;
        const uint32_t a = round < 16 ? uint32_t(round) : seed >> 7, b = round < 16 ? seed >> 28 : seed * 7;
        const uint32_t expected = host::run(which, a, b), answer = m.call(uint32_t(c.program.entry), {which, a, b});
        if (m.stopped) std::printf("  test %u of round %d stopped at %08X: %s\n", which, round, m.stopped->address, nue::legacy::arm::a32_stop_name(m.stopped->why));
        else if (answer != expected) std::printf("  test %u of round %d: %08X, and here %08X\n", which, round, answer, expected);
        const bool good = !m.stopped && answer == expected;
        CHECK(good);
        if (!good && ++bad == 5) break;
    }
}

int main(int argc, char**) {
    if (argc < 2) return 2;
#define ONE(name) run(#name, name##_module);
    COMPILED_EACH(ONE)
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
