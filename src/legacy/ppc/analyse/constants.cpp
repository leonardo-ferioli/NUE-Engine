// What the program shows to be the same every time: quantisation registers that nobody writes, and stores that go to the write-gather pipe.
//
// Every vertex of a GameCube or Wii game goes through `lis r3, 0xCC01; stfs f1, -0x8000(r3)`, often with the lis at the top of the function and the stores in a loop. A
// store counts as proved when its address is the pipe on every path from the start of the function: made of two instructions, or read from a constant of the second
// small data area. Everything else stays a store, which looks at its address each time.
#include "analyse/explore.hpp"
#include "analyse/flow.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr uint32_t kPipeBytes = 32;                     // any address in there is the pipe

void find_gqrs(Explorer& e) {
    Unit& u = e.unit;
    std::fill(std::begin(u.gqr_known), std::end(u.gqr_known), u.cpu->paired);
    if (!u.cpu->paired) return;
    // Code that the bridge answers for is not run: OSLoadContext writes all of them.
    std::vector<std::pair<uint32_t, uint32_t>> replaced;
    for (const auto& [address, s] : e.starts) if (s.outside) replaced.emplace_back(address, address + s.size);
    for (const auto& [address, f] : u.functions) if (u.options.restore_context.contains(address)) replaced.emplace_back(address, address + f.size);
    const auto runs = [&](uint32_t at) { return std::none_of(replaced.begin(), replaced.end(), [at](const auto& r) { return at - r.first < r.second - r.first; }); };
    for (const Code::Part& p : e.code.parts())
        for (size_t n = 0; n < p.ops.size(); ++n) {
            if (p.ops[n] != Op::mtspr) continue;
            const uint32_t at = p.begin + uint32_t(n * 4), spr = e.code.at(at).spr();
            const bool user = u.cpu->user_gqr && spr >= 896 && spr < 904;
            if ((user || (spr >= 912 && spr < 920)) && runs(at)) u.gqr_known[spr & 7] = false;
        }
}

void find_pipe_stores(Explorer& e) {
    Unit& u = e.unit;
    if (!u.options.gather_pipe) return;
    const uint32_t pipe = u.options.gather_pipe & ~(kPipeBytes - 1);
    for (const auto& [address, f] : u.functions) {
        if (f.flat) continue;                                                   // it may be entered anywhere, with anything in its registers
        const Machine machine(u, address, e.restores);
        Flow flow(u, e.code, machine, u.jump_tables, address, address + f.size);
        if (!flow.run()) continue;
        flow.each([&](const Insn& i, const State& s) {
            const Access* a = access(i.op);
            if (!a || !a->store) return;
            const Value to = machine.address(s, i, *a);
            if (to.kind == Value::Number && !to.presumed && to.add - pipe < kPipeBytes) u.pipe_stores.insert(i.address);
        });
    }
}
}  // namespace

void find_constants(Explorer& e) {
    find_gqrs(e);
    find_pipe_stores(e);
}

}  // namespace nue::legacy::ppc::tool::analysis
