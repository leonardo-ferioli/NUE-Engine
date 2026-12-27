#include "passes/operands.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool::passes {
namespace {

bool is_update(std::string_view name) {
    return (name.starts_with('l') || name.starts_with("st") || name.starts_with("psq_")) && (name.ends_with('u') || name.ends_with("ux"));
}
// The first operand is read like the others: stores, and what writes no register of the four files.
bool first_is_read(std::string_view name) {
    for (const std::string_view prefix : {"st", "psq_st", "mt", "dcb", "icbi", "dst", "tlb", "slb", "ecowx"}) if (name.starts_with(prefix)) return true;
    return false;
}
bool single(Op op, std::string_view name) {                             // writes both halves of a register of the 750 family
    if (op == Op::fabs || op == Op::fnabs) return false;
    return op == Op::fres || op == Op::frsp || name.starts_with("lfs") || (name.starts_with('f') && name.ends_with('s'));
}
}  // namespace

Regs condition_fields(uint32_t mask) {
    Regs r;
    for (uint32_t n = 0; n < 8; ++n) if (mask & (0x80u >> n)) r |= one(kCr + n);
    return r;
}

Touch touch(const Insn& i, const Profile& cpu) {
    Touch t;
    if (i.op == Op::invalid) return t;
    const OpInfo& o = info(i.op);
    const std::string_view name = o.name;
    const bool fpscr = name.starts_with("mtfs"), pair = o.ext == Ext::Paired;                             // the fields and bits of mtfsb0 and mtfsfi are FPSCR's
    const bool both = cpu.paired && (pair || single(i.op, name));
    for (size_t k = 0; k < 6 && o.operands[k] != Field::none; ++k) {
        const Kind kind = info(o.operands[k]).kind;
        const uint32_t n = uint32_t(i.operand(o.operands[k]));
        Regs r;
        switch (kind) {
            case Kind::Gpr: r = one(kGpr + n); break;
            case Kind::Fpr:
                r = one(kFpr + n);
                if (cpu.paired && (pair || (k == 0 && !first_is_read(name)))) r |= one(kHalf + n);
                break;
            case Kind::Vr: r = one(kVr + n); break;
            case Kind::CrField: if (!fpscr && !(i.op == Op::mcrfs && k == 1)) r = one(kCr + n); break;
            case Kind::CrBit: if (!fpscr) r = one(kCr + (n >> 2)); break;
            default: break;
        }
        const bool first = k == 0 && kind != Kind::Number && !first_is_read(name);
        if (!first) { t.read |= r; continue; }
        t.written |= r;
        if (kind == Kind::CrBit) t.read |= r;                           // the other three bits stay
        else if (kind == Kind::Fpr && cpu.paired && !both) t.whole |= one(kFpr + n);
        else t.whole |= r;
    }
    switch (i.op) {
        case Op::rlwimi: case Op::rldimi: t.read |= one(kGpr + i.ra()); break;
        case Op::mfcr: t.read |= condition_fields(0xFF); break;
        case Op::mfocrf: t.read |= condition_fields(i.bits(12, 20)); break;
        case Op::mtcrf: case Op::mtocrf: t.written |= condition_fields(i.bits(12, 20)); t.whole |= condition_fields(i.bits(12, 20)); break;
        case Op::bc: case Op::bclr: case Op::bcctr: if (i.rd() & 0x10) t.read = {}; break;                 // BO: whatever the condition says
        case Op::lmw: t.written |= range(kGpr + i.rd(), kGpr + 31); t.whole |= range(kGpr + i.rd(), kGpr + 31); break;
        case Op::stmw: t.read |= range(kGpr + i.rd(), kGpr + 31); break;
        case Op::lswi: case Op::lswx: t.written |= range(kGpr + i.rd(), kGpr + 31) | one(kGpr) | range(kGpr + 3, kGpr + 12); break;       // as many as XER says; after r31 comes r0
        case Op::stswi: case Op::stswx: t.read |= range(kGpr + i.rd(), kGpr + 31) | one(kGpr) | range(kGpr + 3, kGpr + 12); break;
        default: break;
    }
    if (is_update(name)) { t.written |= one(kGpr + i.ra()); t.whole |= one(kGpr + i.ra()); }
    return t;
}

bool memory(const Insn& i, const Profile& cpu, Memory& m) {
    m = {};
    switch (i.op) {
        case Op::invalid: case Op::lmw: case Op::stmw: case Op::lswi: case Op::lswx: case Op::stswi: case Op::stswx: case Op::lvsl: case Op::lvsr: return false;
        default: break;
    }
    const OpInfo& o = info(i.op);
    std::string_view name = o.name;
    if (name.starts_with("dcbz")) { m.store = m.indexed = true; m.bytes = name == "dcbz_l" ? 32 : cpu.dcbz_bytes; return true; }
    m.update = is_update(name);
    const bool pair = name.starts_with("psq_");
    if (pair) name.remove_prefix(4);
    if (name.starts_with("st")) { m.store = true; name.remove_prefix(2); }
    else if (name.starts_with('l')) name.remove_prefix(1);
    else return false;
    for (const Field f : o.operands) {
        if (f == Field::rB) m.indexed = true;
        else if (f == Field::offset || f == Field::ds || f == Field::ps_offset) m.offset = i.operand(f);
    }
    if (pair) {
        const uint32_t w = uint32_t(i.operand(m.indexed ? Field::ps_WX : Field::ps_W)), gqr = uint32_t(i.operand(m.indexed ? Field::ps_IX : Field::ps_I));
        m.bytes = 8;
        if (w == 0 && gqr == 0) m.what = Memory::What::Pair;
        return true;
    }
    const auto is = [&](std::string_view prefix, uint32_t bytes) { if (!name.starts_with(prefix)) return false; m.bytes = bytes; return true; };
    if (is("fs", 4) || is("fi", 4) || is("veb", 1) || is("veh", 2) || is("vew", 4) || is("b", 1) || is("h", 2)) return true;
    if (is("fd", 8)) { m.what = Memory::What::Fpr; return true; }
    if (is("v", 16)) { if (name == "vx" || name == "vxl") m.what = Memory::What::Vector; return true; }
    const bool plain = name == "w" || name == "wz" || name == "d" || name == "wu" || name == "wzu" || name == "du" || name == "wx" || name == "wzx" || name == "dx" || name == "wux" ||
        name == "wzux" || name == "dux";                                // not lwa, lwbrx, lwarx
    if (is("w", 4) || is("d", 8)) { if (plain && m.bytes == (cpu.mode64 ? 8u : 4u)) m.what = Memory::What::Gpr; return true; }
    return false;
}

}  // namespace nue::legacy::ppc::tool::passes
