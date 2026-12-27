// What a real Cell gave (cell_results.hpp), held against the recompiled code and against the model.
#include "altivec/cell_results.hpp"
#include "altivec/harness.hpp"

#include <cstdlib>
#include <sstream>

namespace nue::legacy::ppc::test {
namespace {

Bytes parse(const std::string& hex) {
    Bytes b{};
    for (size_t k = 0; k < 16; ++k) b[k] = uint8_t(std::strtoul(hex.substr(2 * k, 2).c_str(), nullptr, 16));
    return b;
}
struct Known {
    std::string name, summary;
    std::vector<Bytes> operands;
    int number = 0;
    uint32_t vscr = 0;
    Bytes low{}, high{};
    bool record = false, range = false;
};
Known read(const char* line) {
    Known k;
    std::istringstream in(line);
    std::string word;
    in >> k.name;
    if (k.name.ends_with('.')) { k.record = true; k.name.pop_back(); }
    while (in >> word && word != "=") {
        if (word == "vscr") { in >> word; k.vscr = uint32_t(std::strtoul(word.c_str(), nullptr, 16)); }
        else if (word.size() == 32) k.operands.push_back(parse(word));
        else k.number = std::atoi(word.c_str());
    }
    in >> word;
    k.low = k.high = parse(word);
    while (in >> word) {
        if (word == "to") { in >> word; k.high = parse(word); k.range = true; }
        else k.summary = word;
    }
    return k;
}
// The function of the guest with this instruction over v4, v5 and v6.
const tool::Insn* find(const Known& k, std::vector<tool::Insn>& all) {
    if (all.empty()) for (size_t n = 0; n < guest().words.size(); ++n) all.push_back(guest().insn(n));
    for (const tool::Insn& i : all) {
        const tool::OpInfo& o = tool::info(i.op);
        if (i.rd() != 3 || k.name != o.name || (has_record(i.op) && i.record_vector() != k.record)) continue;
        if (has_field(i.op, tool::Field::vA) && (i.ra() != 4 || i.rb() != 5)) continue;
        bool same_number = true;
        for (const tool::Field f : o.operands) if (f != tool::Field::none && tool::info(f).kind == tool::Kind::Number) same_number = i.operand(f) == k.number;
        if (same_number) return &i;
    }
    return nullptr;
}
}  // namespace

void what_a_cell_gave() {
    VectorGuest& g = guest();
    std::vector<tool::Insn> all;
    int compared = 0;
    for (const char* line : kCellResults) {
        const Known k = read(line);
        const tool::Insn* const i = find(k, all);
        CHECK(i != nullptr);
        if (!i) { std::printf("  not in the guest: %s\n", line); continue; }
        if (!kRules.exact && !kRules.tables && on_floats(i->op)) continue;                                   // the options that give exactness up
        Vectors before;
        before.vscr = k.vscr;
        size_t next = 0;
        for (const tool::Field f : tool::info(i->op).operands) {                                             // in the order of the assembler
            if (f == tool::Field::vA) before.v[i->ra()] = k.operands[next++];
            else if (f == tool::Field::vB) before.v[i->rb()] = k.operands[next++];
            else if (f == tool::Field::vC) before.v[i->rc()] = k.operands[next++];
        }
        CHECK_EQ(int(next), int(k.operands.size()));

        // The model with every rule has to say the same as the console, bit by bit.
        Vectors expected = before;
        Freedom none, freedom;
        FloatRules strict;
        strict.exact = true;
        CHECK(model(expected, *i, none, strict));
        for (int w = 0; w < 4; ++w) {
            const uint32_t v = element<uint32_t>(expected.v[3], w), low = element<uint32_t>(k.low, w), high = element<uint32_t>(k.high, w);
            CHECK(k.range ? v >= low && v <= high : v == low);
        }
        if (k.summary == "sat" || k.summary == "nosat") CHECK_EQ(expected.vscr & kPpcSat, k.summary == "sat" ? 1u : 0u);
        else if (!k.summary.empty()) CHECK_EQ(expected.cr6(), k.summary == "all" ? 8u : k.summary == "none" ? 2u : 0u);
        // And the code what the model says, but for what its options leave to the host.
        Vectors loose = before;
        CHECK(model(loose, *i, freedom));
        put(g.ctx, before);
        g.call(i->address);
        ++compared;
        if (const Vectors found = get(g.ctx); !same(expected, found, 3, freedom)) report(*i, before, expected, found);
    }
    std::printf("  %d results of a Cell\n", compared);
    CHECK(compared > (on_floats(tool::Op::vaddfp) && kRules.tables ? 360 : 250));
}

}  // namespace nue::legacy::ppc::test
