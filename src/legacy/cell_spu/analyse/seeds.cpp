#include "analyse/seeds.hpp"

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;

bool makes_frame(const Unit& u, uint32_t address) {
    constexpr uint32_t kStoreLink = 0x24004080;                     // stqd $0, 16($1)
    for (uint32_t n = 0; n < 8; ++n, address += 4) {                // compilers move other instructions in front of it
        if (!u.program.holds(address)) return false;
        const uint32_t word = u.program.word(address);
        if (word == kStoreLink) return true;
        if (word == 0 || flow(u, isa::decode(word), address) != Flow::Next) return false;
    }
    return false;
}

std::set<uint32_t> made_addresses(const Unit& u, const Flows& flows) {
    std::set<uint32_t> made;
    flows.each([&](uint32_t at, const Insn& n, const Values& before) {
        // Constants are addresses where the program has one of its own; one that lies anywhere adds them to the program counter. A small number of `il` is a number, unless it goes
        // into the link register.
        const bool sum = n.op == Op::a || (n.op == Op::ai && u.options.relocatable), constant = n.op == Op::ila || n.op == Op::iohl || (n.op == Op::il && n.rt == 0);
        if (!sum && (!constant || u.options.relocatable)) return;
        std::optional<uint32_t> number;
        if (n.op == Op::ila || n.op == Op::il) number = uint32_t(n.imm);
        else {
            Values after = before;
            step(u, at, n, after);
            number = number_of(u, after[n.rt]);
        }
        if (number && u.program.holds(*number)) made.insert(*number);
    });
    return made;
}

std::map<uint32_t, uint32_t> known_stores(const Unit& u, const Flows& flows) {
    std::map<uint32_t, uint32_t> stores;
    flows.each([&](uint32_t at, const Insn& n, const Values& before) {
        if (n.op == Op::stqa || n.op == Op::stqr) stores[at] = isa::target(n, at) & kQuadMask;
        if (n.op != Op::stqd) return;
        if (const std::optional<uint32_t> base = number_of(u, before[n.ra])) stores[at] = (*base + uint32_t(n.imm)) & kQuadMask;
    });
    return stores;
}

bool find_pointed(Unit& u, Explorer& x, const std::set<uint32_t>& made) {
    bool found = false;
    const auto look = [&](uint32_t place) {
        if (x.starts().contains(place) || !makes_frame(u, place) || !x.attempt(place)) return;
        x.function(place);
        found = true;
    };
    for (const uint32_t place : made) look(place);
    // The rest are data as a rule. Those in the middle of the code are places that a register leads to: the program chose between two of them, or gave one away.
    uint32_t first = 0, last = kWords;
    while (first < kWords && !u.code[first]) ++first;
    while (last > first && !u.code[last - 1]) --last;
    for (const uint32_t place : made) {
        if (place / 4 < first || place / 4 >= last || u.code[place / 4] || flow(u, u.insn(place), place) == Flow::Stop || !x.attempt(place)) continue;
        x.place(place);
        found = true;
    }
    for (uint32_t w = 0; w < kWords; ++w) {
        if (!u.program.there[w] || u.code[w]) continue;
        const uint32_t word = u.program.word(w * 4);
        if (word && u.program.holds(word)) look(word);
    }
    return found;
}

}  // namespace nue::legacy::cell_spu::tool
