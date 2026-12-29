#include "analyse/explore.hpp"

#include <memory>

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;

namespace {
// The address of a place in the program is the code of a `stop`, so every table looks like instructions. A real one has 14 bits; larger addresses have more.
bool is_no_stop(const Insn& n) { return n.op == Op::stop && n.word > 0x3FFF; }
}  // namespace

void Explorer::called(uint32_t target, bool sure, std::vector<uint32_t>& open) {
    if (!sure) return doubtful_.push_back(target);
    starts_.insert(target);
    open.push_back(target);
}

// One instruction, which is known to be one. `on`: the next one is code as well.
void Explorer::step(uint32_t address, const Insn& n, bool sure, std::vector<uint32_t>& open, bool& on) {
    if (flow(u_, n, address) == Flow::Call && known(address, n)) {
        const uint32_t to = isa::target(n, address);
        called(to, sure, open);
        if (returns_[to / 4]) u_.goes_on.set(address / 4);
    }
    on = false;
    each_way(u_, address, n, [&](uint32_t to) {
        if (to == next(address)) on = true;
        else open.push_back(to);
    });
}

void Explorer::follow(uint32_t from, bool sure) {
    std::vector<uint32_t> open{from};
    while (!open.empty()) {
        uint32_t at = open.back();
        open.pop_back();
        for (bool on = true; on; at = next(at)) {
            if (!u_.program.holds(at) || (u_.code[at / 4] && (!sure || u_.sure[at / 4]))) break;
            u_.code.set(at / 4);
            if (sure) u_.sure.set(at / 4);
            step(at, u_.insn(at), sure, open, on);
        }
    }
}

bool Explorer::attempt(uint32_t from) {
    if (!u_.program.holds(from) || refused_[from / 4]) return false;
    if (u_.code[from / 4]) return true;
    const auto tried = std::make_unique<Words>();
    std::vector<uint32_t> open{from};
    const auto no_code = [&] { refused_.set(from / 4); return false; };
    if (u_.program.word(from) == 0) return no_code();                   // `stop 0`: memory that nobody wrote
    while (!open.empty()) {
        uint32_t at = open.back();
        open.pop_back();
        for (bool on = true; on; at = next(at)) {
            if (!u_.program.holds(at) || u_.tables[at / 4]) return no_code();
            if (u_.code[at / 4] || (*tried)[at / 4]) break;
            const Insn n = u_.insn(at);
            const Flow f = flow(u_, n, at);
            if (f == Flow::Illegal || is_no_stop(n)) return no_code();
            if (f == Flow::Call) {
                // A call that counts from here goes to code of this program. One to an absolute address may go to a kernel that is always there.
                const uint32_t to = isa::target(n, at);
                if (known(at, n) ? flow(u_, u_.insn(to), to) == Flow::Illegal : n.op == Op::brsl && !leads_away(u_, n, at)) return no_code();
            }
            tried->set(at / 4);
            on = false;
            each_way(u_, at, n, [&](uint32_t to) {
                if (to == next(at)) on = true;
                else open.push_back(to);
            });
        }
    }
    follow(from, false);
    return true;
}

// From an instruction to those that lead to it, until nothing changes. Most code leads to higher addresses, so going down through them settles nearly everything at once.
void Explorer::work_out_returns() {
    for (bool changed = true; changed; ) {
        changed = false;
        for (uint32_t w = kWords; w-- > 0; ) {
            if (!u_.code[w] || returns_[w]) continue;
            const uint32_t at = w * 4;
            const Insn n = u_.insn(at);
            const Flow f = flow(u_, n, at);
            bool back = f == Flow::Return || ((f == Flow::Register || f == Flow::RegisterBranch) && (!u_.targets.contains(at) || leads_on_.contains(at)));
            if (has_target(f) && f != Flow::Call && leads_away(u_, n, at)) back = true;
            each_way(u_, at, n, [&](uint32_t to) { back = back || returns_[to / 4]; });
            if (back) returns_.set(w), changed = true;
        }
    }
}

bool Explorer::begins_well(uint32_t from) const {
    for (uint32_t at = from; ; at = next(at)) {
        if (!u_.program.holds(at) || u_.tables[at / 4] || (at == from && u_.program.word(at) == 0)) return false;
        const Insn n = u_.insn(at);
        const Flow f = flow(u_, n, at);
        if (f != Flow::Next || u_.code[at / 4] || next(at) == from) return f != Flow::Illegal && !is_no_stop(n);
    }
}

// Whether what lies behind a stop does something. Stops alone are the words of a table.
bool Explorer::does_something(uint32_t from) const {
    for (uint32_t at = from; u_.program.holds(at) && at - from < 64; at += 4) {
        const Op op = u_.insn(at).op;
        if (op != Op::nop && op != Op::lnop) return op != Op::stop;
    }
    return false;
}

// As certain as the call itself. Only when the words there are no instructions at all, the call was one that does not come back after all.
bool Explorer::behind(uint32_t call) {
    const uint32_t at = next(call);
    if (!begins_well(at)) return false;
    u_.goes_on.set(call / 4);
    follow(at, u_.sure[call / 4]);
    return true;
}

bool Explorer::settle() {
    bool added = false;
    for (bool again = true; again; added = added || again) {
        again = false;
        for (std::vector<uint32_t> all; !doubtful_.empty(); ) {
            all.swap(doubtful_);
            for (const uint32_t target : all) if (!starts_.contains(target) && attempt(target)) starts_.insert(target), again = true;
            all.clear();
        }
        work_out_returns();
        // Functions that come back.
        for (uint32_t w = 0; w < kWords; ++w) {
            if (!u_.code[w] || u_.goes_on[w]) continue;
            const uint32_t at = w * 4;
            const Insn n = u_.insn(at);
            if (flow(u_, n, at) != Flow::Call) continue;
            if (!known(at, n) || !returns_[isa::target(n, at) / 4]) continue;
            again = behind(at) || again;
        }
        if (again) continue;
        // Calls to places that nobody knows come back as a rule.
        for (uint32_t w = 0; w < kWords; ++w) {
            if (!u_.code[w] || u_.goes_on[w]) continue;
            const uint32_t at = w * 4;
            const Insn n = u_.insn(at);
            const Flow f = flow(u_, n, at);
            if (f != Flow::RegisterCall && (f != Flow::Call || known(at, n))) continue;
            again = behind(at) || again;
        }
        if (again) continue;
        // Behind a stop there is code when the host answers it: a system call. And a call may come back in a way that does not show.
        for (uint32_t w = 0; w < kWords; ++w) {
            if (!u_.code[w] || u_.goes_on[w]) continue;
            const uint32_t at = w * 4;
            const Insn n = u_.insn(at);
            const Flow f = flow(u_, n, at);
            if (f != Flow::Call && (f != Flow::Stop || n.word == 0)) continue;
            if (does_something(next(at)) && attempt(next(at))) u_.goes_on.set(w), again = true;
        }
    }
    return added;
}

}  // namespace nue::legacy::cell_spu::tool
