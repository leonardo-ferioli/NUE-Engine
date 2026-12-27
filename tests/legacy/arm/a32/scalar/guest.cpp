// A program of all the cases for each of the three processors.
#include "cases.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace scalar;
using namespace nue::legacy::arm;

static Program program(const char* name, Isa isa, uint32_t cpu, uint32_t base) {
    A32Asm a(base);
    Program p;
    p.name = name;
    p.isa = isa;
    const auto begin = [&](const std::string& what, bool thumb) { a.align(4); p.functions.push_back({a.here() | uint32_t(thumb), 0, what, false}); };
    for (const Case& c : cases(cpu)) {
        begin(c.name, c.thumb);
        c.code(a);
        if (c.thumb) a.t_bx(14);
        else a.bx(14);
        a.pool();
    }
    for (const Refusal& r : refusals(cpu)) {
        begin(r.name, r.thumb);
        r.code(a);
        if (r.thumb) a.t_bx(14);
        else a.bx(14);
    }
    for (const Question& q : questions()) {
        begin(q.name, false);
        ask(a, q);
        a.bx(14);
    }
    Segment s;
    s.name = "text";
    s.address = base;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    const std::filesystem::path folder = argv[1];
    if (save(program("v4", Isa::V4T, kV4, 0x08000000), folder / "v4", &error) && save(program("v5", Isa::V5TE, kV5, 0x02000000), folder / "v5", &error) &&
        save(program("v6", Isa::V6K, kV6, 0x00100000), folder / "v6", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
