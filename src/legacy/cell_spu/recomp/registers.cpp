#include "recomp/registers.hpp"

#include <algorithm>

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;
using isa::Shape;

bool asks_host(const Insn& n) { return n.op == Op::rdch || n.op == Op::wrch; }

Registers reads(const Insn& n) {
    Registers r;
    const isa::Info& i = isa::info(n.op);
    if (n.op == Op::mtspr) return r;                                                // an SPU has no such registers
    if (i.uses & isa::kReadsA) r.set(n.ra);
    if (i.uses & isa::kReadsB) r.set(n.rb);
    if (i.uses & isa::kReadsC) r.set(n.rc);
    if (i.uses & isa::kReadsT) r.set(n.rt);
    return r;
}
Registers writes(const Insn& n) {
    Registers r;
    if (isa::info(n.op).uses & isa::kWritesT) r.set(n.rt);
    return r;
}

namespace {
// What an instruction does to the difference between locals and context.
Registers after(const Insn& n, Flow f, const Registers& dirty) {
    switch (f) {
        case Flow::Call: case Flow::RegisterCall: case Flow::Stop: return {};
        default: break;
    }
    if (f == Flow::Illegal) return dirty;
    if (asks_host(n) || n.op == Op::sync) return {};                                // rdch writes into the context, and the local is loaded from there
    return dirty | writes(n);
}
// Whether the registers have to be right before the instruction has done its work: it leaves, or may leave, in the middle of it.
bool gives_back(const Insn& n, Flow f) {
    switch (f) {
        case Flow::Next: {
            const Shape s = isa::info(n.op).shape;
            return asks_host(n) || n.op == Op::sync || s == Shape::HAB || s == Shape::HAI;
        }
        case Flow::Jump: case Flow::Branch: case Flow::ReadPlace: return false;
        default: return true;
    }
}
// Inside of the function nothing follows: it returns, and is entered again.
bool ends(const Insn& n, Flow f) { return f == Flow::Stop || n.op == Op::sync; }
}  // namespace

RegisterUse::RegisterUse(const Unit& u, const Function& f) : u_(u), f_(f), dirty_(f.code.size()), live_(f.code.size()), dirty_after_(f.code.size()), live_after_(f.code.size()) {
    for (const uint32_t at : f.code) all_ |= reads(u.insn(at)) | writes(u.insn(at));
    work_out_dirty();
    work_out_live();
}

size_t RegisterUse::index(uint32_t address) const { return size_t(std::lower_bound(f_.code.begin(), f_.code.end(), address) - f_.code.begin()); }

template <class Take> void RegisterUse::each_inside(size_t n, Take take) const {
    const uint32_t at = f_.code[n];
    const Insn insn = u_.insn(at);
    if (ends(insn, flow(u_, insn, at))) return;
    each_way(u_, at, insn, [&](uint32_t to) { if (u_.function_of(to) == &f_) take(index(to)); });
}

void RegisterUse::work_out_dirty() {
    std::vector<size_t> open;
    for (size_t n = f_.code.size(); n-- > 0; ) open.push_back(n);
    while (!open.empty()) {
        const size_t n = open.back();
        open.pop_back();
        const Insn insn = u_.insn(f_.code[n]);
        const Registers now = after(insn, flow(u_, insn, f_.code[n]), dirty_[n]);
        dirty_after_[n] = now;
        each_inside(n, [&](size_t to) {
            const Registers all = dirty_[to] | now;
            if (all != dirty_[to]) dirty_[to] = all, open.push_back(to);
        });
    }
}

// What the C++ of an instruction needs, when live_after_ is known.
Registers RegisterUse::needed(size_t n, const Insn& insn) const {
    const uint32_t at = f_.code[n];
    const Flow f = flow(u_, insn, at);
    if (f == Flow::Illegal) return dirty_[n];
    Registers all = live_after_[n];
    if (f == Flow::Call || f == Flow::RegisterCall) all.reset();                    // loaded anew behind it: the other function may have written them
    all = (all & ~writes(insn)) | reads(insn);
    if (gives_back(insn, f)) all |= isa::info(insn.op).uses & isa::kLinks ? dirty_[n] & ~writes(insn) : dirty_[n];      // a link is written first, and goes back as well
    return all;
}

void RegisterUse::work_out_live() {
    std::vector<std::vector<size_t>> before(f_.code.size());
    for (size_t n = 0; n < f_.code.size(); ++n) each_inside(n, [&](size_t to) { before[to].push_back(n); });
    std::vector<size_t> open;
    for (size_t n = 0; n < f_.code.size(); ++n) {
        const uint32_t at = f_.code[n];
        const Insn insn = u_.insn(at);
        if (!ends(insn, flow(u_, insn, at))) {
            bool leaves = false;
            each_way(u_, at, insn, [&](uint32_t to) { leaves = leaves || way_to(u_, f_, at, to).leaves(); });
            if (leaves || (has_target(flow(u_, insn, at)) && leads_away(u_, insn, at))) live_after_[n] = dirty_after_[n];
        }
        open.push_back(n);
    }
    std::vector<bool> done(f_.code.size());
    while (!open.empty()) {
        const size_t n = open.back();
        open.pop_back();
        const Registers now = needed(n, u_.insn(f_.code[n])) | live_[n];
        if (done[n] && now == live_[n]) continue;
        done[n] = true;
        live_[n] = now;
        for (const size_t from : before[n]) {
            const Registers all = live_after_[from] | now;
            if (all != live_after_[from] || !done[from]) live_after_[from] = all, open.push_back(from);
        }
    }
}

}  // namespace nue::legacy::cell_spu::tool
