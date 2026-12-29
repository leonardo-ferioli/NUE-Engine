// What a real compiler makes of program.cpp, analysed and held against the compiler's own symbols: every function, every switch, nothing that is data.
#include "a64/analyse/function.hpp"
#include "a64/switches/compiled/elf.hpp"
#include "compiled64_names.h"
#include "nue_test.h"

#include <set>

using namespace nue::legacy::arm::tool;
using a64::Way;

// A function as the analysis sees it: for whoever reads the log of a failure.
static void show(const a64::Image& image, uint32_t offset, uint32_t size) {
    static int shown = 0;
    if (++shown > 6) return;
    for (uint32_t o = offset; o < offset + std::min(size, 400u); o += 4) std::printf("    %X %s\n", o, a64::format(image.instruction(o)).c_str());
}

// Everything in it has to become C++ as well.
static void translated(const a64_test::Compiled& c) {
    Unit unit;
    unit.program = c.program;
    a64::translate(unit);
    for (size_t k = 0; k < std::min<size_t>(unit.problems.size(), 12); ++k) std::printf("  %s\n", unit.problems[k].c_str());
    CHECK(unit.problems.empty());
    CHECK(!unit.code.empty());
}

static void against_the_symbols(const a64_test::Compiled& c, bool tables) {
    Unit unit;
    unit.program = c.program;
    const a64::Image image(unit.program);
    const a64::Analysis found = a64::analyse(unit, image);
    for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
    CHECK(unit.problems.empty());
    for (const std::string& n : unit.notes) std::printf("  %s\n", n.c_str());

    size_t wrong = 0;
    for (const auto& [offset, f] : found.functions) for (uint32_t o = offset; o < offset + f.size; o += 4) {
        if (c.truth.code(o) || found.constants.count(o)) continue;
        if (++wrong <= 5) std::printf("  %X in %s is data\n", o, f.name.c_str());
    }
    CHECK_EQ(wrong, size_t(0));

    size_t missing = 0, sizes = 0, switches = 0, jumps = 0;
    for (const a64_test::Truth::Function& t : c.truth.functions) {
        if (!t.size) continue;
        const a64::CodeFunction* const f = found.find(t.offset);
        if (tables ? !f : std::none_of(found.functions.begin(), found.functions.end(), [&](const auto& e) { return e.second.contains(t.offset); })) {
            ++missing;
            std::printf("  %s at %X was not found\n", t.name.c_str(), t.offset);
            continue;
        }
        if (!f) continue;                                               // only one other goes there, and it stands right behind that one: a part of it
        if (tables && f->size != t.size) { ++sizes; std::printf("  %s at %X has %X bytes, not %X\n", t.name.c_str(), t.offset, t.size, f->size); }
        for (const auto& [at, way] : f->ways) {
            switches += way == Way::Switch;
            const uint32_t word = uint32_t(image.read(at, 4));
            if ((word & 0xFFFFFC1F) == 0xD65F0000 && way != Way::Return) { ++wrong; std::printf("  %s: the ret at %X is %d\n", t.name.c_str(), at, int(way)); show(image, t.offset, t.size); }
        }
        // What the source says about its functions: these have switches and never end in a call of something unknown.
        for (const char* const n : {"interpret", "by_sign", "by_byte", "by_wide", "far_apart", "labels"}) if (t.name.find(n) != std::string::npos) for (const auto& [at, way] : f->ways) {
            if (way != Way::Jump) continue;
            ++jumps;
            std::printf("  %s: the jump at %X is not resolved\n", t.name.c_str(), at);
            show(image, t.offset, t.size);
        }
        if (tables && t.name.find("guarded") != std::string::npos) CHECK(!f->resumes.empty());                  // landing pads
        if (t.name.find("give_up") != std::string::npos) CHECK(!f->returns);
    }
    CHECK_EQ(missing, size_t(0));
    CHECK_EQ(sizes, size_t(0));
    CHECK_EQ(jumps, size_t(0));
    CHECK_EQ(wrong, size_t(0));
    CHECK(switches >= (c.program.name.rfind("O0", 0) == 0 ? 3u : 5u));    // without optimization only the ones with few holes get a table
    std::printf("  %zu functions, %zu with symbols, %zu switches\n", found.functions.size(), c.truth.functions.size(), switches);
}

int main() {
    for (const char* const name : {COMPILED_NAMES}) {
        std::printf("%s\n", name);
        a64_test::Compiled c;
        std::string error;
        const bool read = a64_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error);
        CHECK(read);
        if (!read) { std::printf("  %s\n", error.c_str()); continue; }
        c.program.name = name;
        const bool tables = std::string(name).find("_alone") == std::string::npos;
        CHECK(c.program.eh_frame_header != nue::legacy::arm::kNowhere);
        if (!tables) c.program.eh_frame_header = nue::legacy::arm::kNowhere;
        against_the_symbols(c, tables);
        translated(c);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
