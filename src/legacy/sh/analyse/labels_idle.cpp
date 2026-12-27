// Loops that wait: they look at memory, compare, and look again. Nothing but an interrupt or a device can change what they see, and those come when the clock says so; until then every turn is the turn before. The
// generated code lets the time go there at once (SH_IDLE). The idea is katana-recomp's, whose text was not used.
//
// A loop is one when its instructions load, compute and test, store nothing and call nobody, and no turn takes anything from the turn before but what never changes in the loop. The addresses have to be main memory:
// a register of a device can change with time alone, and a program that waits for a line of the picture or for a counter would sleep past it.
#include "analyse/labels.hpp"

namespace nue::legacy::sh::recomp::discovery {
namespace {

constexpr uint32_t kLongest = 24;                                // instructions
constexpr uint32_t kT = 1u << 16, kGbrBit = 1u << 17;            // beside a bit for each general register

struct Use { bool allowed = false; uint32_t reads = 0, writes = 0; };

Use use_of(const Instruction& i) {
    const uint32_t n = 1u << (i.n & 15), m = 1u << (i.m & 15);
    switch (i.op) {
        case Op::nop: return {true, 0, 0};
        case Op::mov_imm: case Op::mov_w_pc: case Op::mov_l_pc: return {true, 0, n};
        case Op::mova: return {true, 0, 1};
        case Op::mov_reg: case Op::exts_b: case Op::exts_w: case Op::extu_b: case Op::extu_w: case Op::swap_b: case Op::swap_w: case Op::neg: case Op::not_: return {true, m, n};
        case Op::movt: return {true, kT, n};
        case Op::add: case Op::sub: case Op::and_: case Op::or_: case Op::xor_: case Op::xtrct: return {true, m | n, n};
        case Op::add_imm: case Op::shll2: case Op::shll8: case Op::shll16: case Op::shlr2: case Op::shlr8: case Op::shlr16: return {true, n, n};
        case Op::shll: case Op::shlr: case Op::shal: case Op::shar: case Op::rotl: case Op::rotr: return {true, n, n | kT};
        case Op::and_imm: case Op::or_imm: case Op::xor_imm: return {true, 1, 1};
        case Op::tst: case Op::cmp_eq: case Op::cmp_hs: case Op::cmp_ge: case Op::cmp_hi: case Op::cmp_gt: case Op::cmp_str: return {true, m | n, kT};
        case Op::tst_imm: case Op::cmp_eq_imm: return {true, 1, kT};
        case Op::cmp_pl: case Op::cmp_pz: return {true, n, kT};
        case Op::clrt: case Op::sett: return {true, 0, kT};
        case Op::mov_b_load: case Op::mov_w_load: case Op::mov_l_load: case Op::mov_l_load_disp: return {true, m, n};
        case Op::mov_b_load_disp: case Op::mov_w_load_disp: return {true, m, 1};
        case Op::mov_b_load_r0: case Op::mov_w_load_r0: case Op::mov_l_load_r0: return {true, m | 1, n};
        case Op::mov_b_load_gbr: case Op::mov_w_load_gbr: case Op::mov_l_load_gbr: return {true, kGbrBit, 1};
        case Op::tst_b_gbr: return {true, 1 | kGbrBit, kT};
        case Op::bt: case Op::bf: case Op::bt_s: case Op::bf_s: return {true, kT, 0};
        case Op::bra: return {true, 0, 0};
        default: return {};
    }
}

bool main_memory(const SectionMap& map, uint32_t a) {
    if (map.program.section_at(a)) return true;
    if (map.profile == Profile::sh4) return a < 0xE0000000u && (a & 0x1C000000u) == 0x0C000000u;
    const uint32_t part = a & 0xDE000000u;                       // cached or not
    return part == 0x06000000u || (a & 0xDFF00000u) == 0x00200000u;
}

// The loop from `first` to the jump back at `last`.
bool only_looks(const SectionMap& map, const Walk& w, uint32_t first, uint32_t last, std::vector<GuestFunction::Look>* unknown) {
    const uint32_t end = last + length(map.at(last));
    if (end - first > 2 * kLongest) return false;
    uint32_t taken = 0, written = 0;                             // what a turn needs from before it, and what it changes
    std::vector<uint8_t> looks;                                  // registers that addresses are made of
    for (uint32_t a = first; a < end; a += 2) {
        const bool slot = a == last + 2;
        if (slot ? !w.slots.count(a) : !w.starts.count(a)) return false;
        const auto how = w.reached.find(a);
        if (a != first && !slot && how != w.reached.end() && (how->second & kJumped)) return false;             // somebody else comes in
        const Instruction& i = map.at(a);
        const Use use = use_of(i);
        if (!use.allowed) return false;
        if (i.is(isa::kBranch) && a != last) {                   // a way out
            if (i.is(isa::kDelayed) || (i.target() >= first && i.target() < end)) return false;
        }
        taken |= use.reads & ~written;
        written |= use.writes;
        if (i.is(isa::kPcRelative) || !i.is(isa::kLoad)) continue;
        if (const auto known = w.learned.looks.find(a); known != w.learned.looks.end()) {
            if (!main_memory(map, known->second)) return false;
            continue;
        }
        GuestFunction::Look look;
        switch (i.op) {
            case Op::mov_b_load_r0: case Op::mov_w_load_r0: case Op::mov_l_load_r0: case Op::tst_b_gbr: return false;                 // two registers
            case Op::mov_b_load_gbr: case Op::mov_w_load_gbr: case Op::mov_l_load_gbr: look.reg = 16; break;
            default: look.reg = i.m; break;
        }
        look.offset = i.displacement();
        looks.push_back(look.reg);
        unknown->push_back(look);
    }
    if (taken & written) return false;
    for (uint8_t r : looks) if (r < 16 && (written >> r & 1)) return false;             // nothing here writes GBR
    return true;
}

}  // namespace

void find_idle(const SectionMap& map, const Walk& w, GuestFunction* f) {
    for (uint32_t a : w.starts) {
        const Instruction& i = map.at(a);
        if ((i.op != Op::bra && !i.is(isa::kConditional)) || i.target() > a || !w.starts.count(i.target())) continue;
        std::vector<GuestFunction::Look> unknown;
        if (!only_looks(map, w, i.target(), a, &unknown)) continue;
        if (unknown.empty()) f->idle.insert(a); else f->idle_if[a] = std::move(unknown);
    }
}

}  // namespace nue::legacy::sh::recomp::discovery
