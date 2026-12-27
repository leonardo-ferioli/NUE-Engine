// What instructions cost: the cycle counts of the ARM7TDMI (its data sheet, "Instruction Cycle Times"), as sums of accesses to memory in sequence (S), out of sequence
// (N) and cycles without memory (I). An access costs what the memory takes that the code or the data is in, and the console says that in [cycles]. README.md of emit/ has
// the names. That a block's cost is summed while translating, and which instructions cost more than their fetch, was read in anygba's emitter (tools/recomp/codegen,
// MIT, Copyright (c) 2026 Henry Nguyen, commit 6c9f1e6); its counts are coarser than these and nothing of it is copied.
#include "a32/passes/passes.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::arm::tool::a32 {
namespace {

int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// "thumb_s_08": the name without the memory, and the top byte of its addresses; -1 when it names none.
int split(std::string& name) {
    const size_t n = name.size();
    if (n < 4 || name[n - 3] != '_' || digit(name[n - 2]) < 0 || digit(name[n - 1]) < 0) return -1;
    const int region = digit(name[n - 2]) << 4 | digit(name[n - 1]);
    name.resize(n - 3);
    return region;
}
// The costs that a name stands for: a row by memory, or one number.
uint32_t* row(Costs& c, const std::string& name) {
    return name == "arm_s" ? c.fetch[0][0] : name == "arm_n" ? c.fetch[0][1] : name == "thumb_s" ? c.fetch[1][0] : name == "thumb_n" ? c.fetch[1][1]
         : name == "word_s" ? c.word[0] : name == "word_n" ? c.word[1] : name == "half_n" ? c.half : nullptr;
}
uint32_t* one(Costs& c, const std::string& name) {
    return name == "internal" ? &c.internal : name == "multiply" ? &c.multiply : name == "coprocessor" ? &c.coprocessor : name == "io_ends_block" ? &c.io_ends_block : nullptr;
}

}  // namespace

Costs read_costs(Unit& unit) {
    Costs c;
    for (const char* const name : {"arm_s", "arm_n", "thumb_s", "thumb_n"}) std::fill_n(row(c, name), 256, 1u);
    for (const char* const name : {"word_s", "word_n", "half_n"}) std::fill_n(row(c, name), 257, 1u);
    for (const bool with_memory : {false, true}) {                      // first what holds everywhere
        for (const auto& [key, value] : unit.options.cycles) {
            std::string name = key;
            const int region = split(name);
            if (with_memory != (region >= 0)) continue;
            uint32_t* const costs = row(c, name);
            if (costs && region >= 0) costs[region] = value;
            else if (costs) std::fill_n(costs, name[0] == 'w' || name[0] == 'h' ? 257 : 256, value);
            else if (uint32_t* const number = region < 0 ? one(c, name) : nullptr) *number = value;
            else if (region < 0 && name == "all_flags") c.all_flags = value != 0;
            else unit.problem("[cycles]: nothing costs what is called {}", key);
        }
    }
    return c;
}

Cost cost(const Instr& i, const Transfer& t, const Costs& c, int region) {
    const uint32_t at = i.pc >> 24, s = c.fetch[i.thumb][0][at], n = c.fetch[i.thumb][1][at], again = s + n;          // `again`: the pipeline is filled anew
    const size_t memory = region >= 0 ? size_t(region) : 256;
    const uint32_t first = c.word[1][memory], further = c.word[0][memory], half = c.half[memory], words = uint32_t(std::popcount(i.list));
    uint32_t all = s;
    if (i.data()) all = s + (i.rs >= 0 ? c.internal : 0);
    else if (i.loads()) all = s + c.internal + (i.op == Op::Ldr ? first : i.op == Op::Ldrd ? first + further : half);
    else if (i.stores()) all = n + (i.op == Op::Str ? first : i.op == Op::Strd ? first + further : half);
    else switch (i.op) {
        case Op::Ldm: all = s + first + (words - 1) * further + c.internal; break;
        case Op::Stm: all = n + first + (words - 1) * further; break;
        case Op::Swp: all = s + 2 * first + c.internal; break;
        case Op::Swpb: all = s + 2 * half + c.internal; break;
        case Op::Mul: all = s + c.multiply * c.internal; break;
        case Op::Mla: case Op::Umull: case Op::Smull: all = s + (c.multiply + 1) * c.internal; break;
        case Op::Umlal: case Op::Smlal: all = s + (c.multiply + 2) * c.internal; break;
        case Op::Mrc: case Op::Mcr: all = s + c.coprocessor * c.internal; break;
        case Op::Bl: case Op::Blx: if (i.thumb && i.size == 4) all = 2 * s; break;                  // two halves
        case Op::Svc: all = s + again; break;
        default: break;
    }
    if (t.kind != Transfer::None && t.kind != Transfer::Stop) all += again;
    if (i.cond == kAlways) return {all, 0};
    return {s, all > s ? all - s : 0};
}

}  // namespace nue::legacy::arm::tool::a32
