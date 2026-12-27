#include "recomp/vector_pairs.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool {
namespace {
constexpr uint32_t kReachLoad = 32, kReachStore = 8;                    // instructions between the parts of a pair

enum class Side : uint8_t { None, Left, Right };
Side load_side(Op op) { return op == Op::lvlx || op == Op::lvlxl ? Side::Left : op == Op::lvrx || op == Op::lvrxl ? Side::Right : Side::None; }
Side store_side(Op op) { return op == Op::stvlx || op == Op::stvlxl ? Side::Left : op == Op::stvrx || op == Op::stvrxl ? Side::Right : Side::None; }

// What one instruction does to a pair around it.
struct Effect {
    bool ends = false;                          // the code leaves, or others may see or change something here: no pair reaches across
    bool loads = false, stores = false;
    uint32_t gprs = 0;                          // the general registers it writes, a bit each
    int vector = -1;                            // the vector register it writes
};
Effect effect(const Insn& i) {
    Effect r;
    switch (i.op) {
        case Op::invalid: case Op::b: case Op::bc: case Op::bclr: case Op::bcctr: case Op::sc: case Op::rfi: case Op::rfid: case Op::tw: case Op::twi: case Op::td: case Op::tdi:
        case Op::sync: case Op::eieio: case Op::isync: case Op::lwarx: case Op::ldarx: case Op::stwcx_rc: case Op::stdcx_rc:
        case Op::lmw: case Op::stmw: case Op::lswi: case Op::lswx: case Op::stswi: case Op::stswx: case Op::mtspr:
            r.ends = true;
            return r;
        default: break;
    }
    const OpInfo& o = info(i.op);
    const std::string_view name = o.name;
    r.stores = name.starts_with("st") || name.starts_with("dcbz");
    r.loads = name.starts_with('l') && i.op != Op::lvsl && i.op != Op::lvsr;
    // The first operand is the result, but for what only reads.
    const bool reads = r.stores || name.starts_with("cmp") || name.starts_with("mt") || name.starts_with("dc") || name.starts_with("ds") || name.starts_with("icbi");
    if (!reads && o.operands[0] != Field::none) {
        const Kind kind = info(o.operands[0]).kind;
        const uint32_t n = uint32_t(i.operand(o.operands[0]));
        if (kind == Kind::Gpr) r.gprs |= 1u << n;
        if (kind == Kind::Vr) r.vector = int(n);
    }
    if ((r.loads || r.stores) && (name.ends_with('u') || name.ends_with("ux"))) r.gprs |= 1u << i.ra();
    return r;
}
uint32_t address_registers(const Insn& i) { return (i.ra() ? 1u << i.ra() : 0u) | 1u << i.rb(); }

// The second part of a store whose first part is at `at`, 0 when there is none: the next access to memory, of the same register.
uint32_t store_partner(const Emitter& e, uint32_t at) {
    const Insn first = e.unit.insn(at);
    const Side side = store_side(first.op);
    for (uint32_t k = 1; k <= kReachStore; ++k) {
        const uint32_t next = at + 4 * k;
        if (next - e.fn.address >= e.fn.size || e.labels.contains(next)) return 0;
        const Insn i = e.unit.insn(next);
        if (const Side other = store_side(i.op); other != Side::None) return other != side && i.rd() == first.rd() ? next : 0;
        const Effect x = effect(i);
        if (x.ends || x.loads || x.stores || (x.gprs & address_registers(first)) || x.vector == int(first.rd())) return 0;
    }
    return 0;
}
// The first part of the store at `at`, 0 when it has none. Of three in a row the first two belong together.
uint32_t store_before(const Emitter& e, uint32_t at) {
    for (uint32_t k = 1; k <= kReachStore && at - 4 * k >= e.fn.address && at >= 4 * k; ++k) {
        const uint32_t before = at - 4 * k;
        if (store_side(e.unit.insn(before).op) == Side::None) continue;
        return store_partner(e, before) == at && store_before(e, before) == 0 ? before : 0;
    }
    return 0;
}
}  // namespace

bool joined_load(const Emitter& e, uint32_t vor, VectorPair& pair) {
    const Insn join = e.unit.insn(vor);
    if (join.op != Op::vor || join.ra() == join.rb()) return false;
    pair = {};
    uint32_t written = 0;
    for (uint32_t at = vor, k = 0; k < kReachLoad; ++k) {
        if (at == e.fn.address || e.labels.contains(at)) return false;  // something else comes to this instruction, without what stands before it
        at -= 4;
        const Insn i = e.unit.insn(at);
        const Effect x = effect(i);
        if (x.ends || x.stores) return false;
        const bool wanted = (x.vector == int(join.ra()) || x.vector == int(join.rb()));
        const Insn found = pair.left ? e.unit.insn(pair.left) : pair.right ? e.unit.insn(pair.right) : Insn{};
        if (wanted && !(found.op != Op::invalid && int(found.rd()) == x.vector)) {             // the last write of one of the two registers
            uint32_t& place = load_side(i.op) == Side::Left ? pair.left : pair.right;
            if (load_side(i.op) == Side::None || place != 0 || (written & address_registers(i))) return false;
            place = at;
            if (pair.left && pair.right) return true;
        }
        written |= x.gprs;
    }
    return false;
}

bool part_of_load(const Emitter& e) {
    const uint32_t mine = e.i.rd();
    for (uint32_t k = 1; k <= kReachLoad; ++k) {
        const uint32_t at = e.i.address + 4 * k;
        if (at - e.fn.address >= e.fn.size || e.labels.contains(at)) return false;
        const Insn i = e.unit.insn(at);
        if (VectorPair p; i.op == Op::vor && (i.ra() == mine || i.rb() == mine) && joined_load(e, at, p) && (p.left == e.i.address || p.right == e.i.address)) return true;
        const Effect x = effect(i);
        if (x.ends || x.stores || x.vector == int(mine)) return false;
    }
    return false;
}

StorePart part_of_store(const Emitter& e, uint32_t& other) {
    other = store_before(e, e.i.address);
    if (other != 0) return StorePart::Second;
    return store_partner(e, e.i.address) != 0 ? StorePart::First : StorePart::Alone;
}

std::string address_of(const Emitter& e, uint32_t instruction) {
    const Insn i = e.unit.insn(instruction);
    return i.ra() == 0 ? e.r(i.rb()) + ".u32" : fmt::format("{}.u32 + {}.u32", e.r(i.ra()), e.r(i.rb()));
}

}  // namespace nue::legacy::ppc::tool
