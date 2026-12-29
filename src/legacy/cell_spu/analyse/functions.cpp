// From the bytes of a program to functions. README.md of recomp/ says what counts as what.
#include "analyse/analysis.hpp"
#include "analyse/seeds.hpp"
#include "analyse/tables.hpp"

#include <cstdio>

namespace nue::legacy::cell_spu::tool {
namespace {
void begin_with(Unit& u, Explorer& x, uint32_t place, bool function, const char* what) {
    if (!u.program.holds(place)) {
        char text[96];
        std::snprintf(text, sizeof text, "%05X: %s, where the program has no code", unsigned(place), what);
        u.problems.push_back(text);
        return;
    }
    if (function) x.function(place);
    else x.place(place);
    x.follow(place, true);
}
}  // namespace

void find_functions(Unit& u) {
    Explorer x(u);
    begin_with(u, x, u.program.entry, true, "the entry");
    for (const uint32_t place : u.options.functions) begin_with(u, x, place, true, "a function of the configuration");
    for (const uint32_t place : u.options.entries) begin_with(u, x, place, false, "an entry of the configuration");
    for (const Symbol& s : u.program.symbols) {
        if (!u.program.holds(s.address)) continue;
        if (s.function) x.function(s.address), x.follow(s.address, true);
        else if (x.attempt(s.address)) x.function(s.address);
    }
    take_tables(u, x);

    std::set<uint32_t> made;
    std::map<uint32_t, uint32_t> stores;
    for (bool again = true; again; ) {
        x.settle();
        std::set<uint32_t> roots = x.starts();
        roots.insert(x.places().begin(), x.places().end());
        const Flows flows(u, roots);
        again = find_targets(u, x, flows);
        made = made_addresses(u, flows);
        stores = known_stores(u, flows);
        again = find_pointed(u, x, made) || again;
    }

    made.insert(x.places().begin(), x.places().end());
    divide(u, x.starts(), x.places());
    find_entries(u, made);
    find_circles(u);
    find_extent(u);
    check(u);
    check_stores(u, stores);
    u.float_flags = u.options.float_flags.value_or(false);
    if (!u.options.float_flags) for (uint32_t w = 0; w < kWords; ++w) if (u.code[w] && u.insn(w * 4).op == isa::Op::fscrrd) u.float_flags = true;
}

}  // namespace nue::legacy::cell_spu::tool
