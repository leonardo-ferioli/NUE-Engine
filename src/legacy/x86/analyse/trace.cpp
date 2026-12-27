#include "analyse/trace.hpp"

#include <algorithm>

namespace nue::legacy::x86::tool {
namespace {
constexpr uint32_t kMostValues = 0x10000;               // no switch is wider: a comparison with more bounds something else

ZydisRegister whole(ZydisRegister r) { return ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LEGACY_32, r); }
bool is_high_byte(const ZydisDecodedOperand& o) { return is_register(o) && o.reg.value >= ZYDIS_REGISTER_AH && o.reg.value <= ZYDIS_REGISTER_BH; }
uint32_t constant(const ZydisDecodedOperand& o, unsigned bits) { return bits >= 32 ? uint32_t(o.imm.value.u) : uint32_t(o.imm.value.u) & ((1u << bits) - 1); }

// Of jcc, as in the low bits of its opcode: 2 b, 3 nb, 4 z, 5 nz, 6 be, 7 nbe, C l, D nl, E le, F nle. -1: no jcc.
int condition(const Insn& i) {
    if (i.d.meta.category != ZYDIS_CATEGORY_COND_BR) return -1;
    const uint8_t op = i.d.opcode;
    const bool jcc = i.d.opcode_map == ZYDIS_OPCODE_MAP_0F ? (op & 0xF0) == 0x80 : i.d.opcode_map == ZYDIS_OPCODE_MAP_DEFAULT && (op & 0xF0) == 0x70;
    return jcc ? op & 15 : -1;
}

struct Range { uint32_t low = 0, high = Trace::kUnbounded; };
// What is known of x behind `cmp x, n` when these conditions held. jz says nothing: such a comparison picks one case, and the table is for the others. The signed ones
// bound from above: compilers check for negative numbers apart, and an index below zero would read before the table.
Range range_of(const std::vector<uint8_t>& held, uint32_t n) {
    Range r;
    bool differs = false;
    const bool negative = int32_t(n) < 0;
    for (const uint8_t c : held) {
        switch (c) {
        case 0x2: case 0xC: if (n) r.high = std::min(r.high, n - 1); break;
        case 0x6: case 0xE: r.high = std::min(r.high, n); break;
        case 0x3: case 0xD: if (!negative) r.low = std::max(r.low, n); break;
        case 0x7: case 0xF: if (!negative) r.low = std::max(r.low, n + 1); break;
        case 0x5: differs = true; break;
        default: break;
        }
    }
    if (differs && n && r.high == n) --r.high;                                  // cmp x, n; ja; je: the last value has no entry
    if (differs && r.low == n) ++r.low;
    return r;
}

bool changes_flags(const Insn& i) {
    const ZydisAccessedFlags* const f = i.d.cpu_flags;
    if (i.d.meta.category == ZYDIS_CATEGORY_CALL) return true;
    return f && ((f->modified | f->set_0 | f->set_1 | f->undefined) & (ZYDIS_CPUFLAG_CF | ZYDIS_CPUFLAG_PF | ZYDIS_CPUFLAG_ZF | ZYDIS_CPUFLAG_SF | ZYDIS_CPUFLAG_OF)) != 0;
}
bool writes_register(const Insn& i, ZydisRegister r) {
    if (i.d.meta.category == ZYDIS_CATEGORY_CALL && (r == ZYDIS_REGISTER_EAX || r == ZYDIS_REGISTER_ECX || r == ZYDIS_REGISTER_EDX)) return true;
    for (unsigned n = 0; n < i.d.operand_count; ++n)
        if (is_register(i.op[n]) && (i.op[n].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0 && whole(i.op[n].reg.value) == r) return true;
    return false;
}
// Whether the variable at `o` may be another one behind the instruction. What push writes is below every variable.
bool disturbs(const Insn& i, const ZydisDecodedOperand& o) {
    if (i.d.meta.category == ZYDIS_CATEGORY_CALL) return true;
    if (o.mem.base != ZYDIS_REGISTER_NONE && writes_register(i, whole(o.mem.base))) return true;
    if (o.mem.index != ZYDIS_REGISTER_NONE && writes_register(i, whole(o.mem.index))) return true;
    if (i.d.meta.category == ZYDIS_CATEGORY_PUSH) return false;
    for (unsigned n = 0; n < i.d.operand_count; ++n) if (is_memory(i.op[n]) && (i.op[n].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) != 0) return true;
    return false;
}
bool same_place(const ZydisDecodedOperand& a, const ZydisDecodedOperand& b) {
    return a.mem.segment == b.mem.segment && a.mem.base == b.mem.base && a.mem.index == b.mem.index && a.mem.scale == b.mem.scale && a.mem.disp.value == b.mem.disp.value;
}
}  // namespace

bool reads_table(const Program& program, const ZydisDecodedOperand& o, Trace& t) {
    if (!is_memory(o) || o.mem.segment == ZYDIS_REGISTER_FS || o.mem.segment == ZYDIS_REGISTER_GS) return false;
    const bool base = o.mem.base != ZYDIS_REGISTER_NONE, index = o.mem.index != ZYDIS_REGISTER_NONE;
    if (base == index) return false;
    const uint32_t table = uint32_t(o.mem.disp.value);
    const unsigned scale = base ? 1 : o.mem.scale;
    if (!(o.size == 8 && scale == 1) && !(o.size == 32 && scale == 4)) return false;
    // The displacement is not always the first entry: it may stand one before the table, or behind it when the index is negative.
    if (!program.find(table) && !program.find(table - 4) && !program.find(table + 4)) return false;
    t.bits = o.size;
    t.table = table;
    t.index = whole(base ? o.mem.base : o.mem.index);
    return true;
}

Trace trace(const Program& program, const std::vector<Insn>& before, size_t end, uint32_t jump, ZydisRegister r) {
    Trace t;
    ZydisRegister reg = whole(r);
    const ZydisDecodedOperand* variable = nullptr;      // in place of `reg`: what was loaded into it
    bool part = false;                                  // only the low byte or word counts from here on
    std::vector<uint8_t> held;                          // the conditions of the branches passed since something wrote the flags
    const auto is_it = [&](const ZydisDecodedOperand& o) {
        return variable ? is_memory(o) && same_place(o, *variable) : is_register(o) && !is_high_byte(o) && whole(o.reg.value) == reg;
    };
    // The flags of a comparison of x with n. True when that bounds x: nothing further back can say more that matters.
    const auto compared = [&](uint32_t n, size_t k) {
        const Range s = range_of(held, n);
        t.low = std::max(t.low, s.low);
        if (s.high >= kMostValues || s.high < t.low) return false;
        t.high = s.high;
        t.since = k;
        return true;
    };
    for (size_t k = end; k-- > 0;) {
        const Insn& i = before[k];
        if (!i.valid) return t;
        const uint32_t then = k + 1 < before.size() ? before[k + 1].address : jump;
        if (const int c = condition(i); c >= 0) {
            held.push_back(uint8_t(then == i.end() ? c ^ 1 : c));
            continue;
        }
        const ZydisDecodedOperand &a = i.op[0], &b = i.op[1];
        const bool touched = i.operands() > 0 && !variable && is_it(a), with_constant = i.operands() == 2 && is_immediate(b);
        const uint32_t n = with_constant ? constant(b, a.size) : 0;
        const bool full = a.size == 32 && !part;
        const ZydisMnemonic m = i.mnemonic();
        if (m == ZYDIS_MNEMONIC_CMP) {
            if (with_constant && !held.empty() && is_it(a) && compared(n, k)) return t;
            held.clear();
            continue;
        }
        if (touched) {
            switch (m) {
            case ZYDIS_MNEMONIC_SUB:                    // also a comparison
                if (!with_constant || !full) return t;
                t.offset -= t.sign * n;
                t.low = 0;
                if (!held.empty() && compared(n, k)) return t;
                held.clear();
                continue;
            case ZYDIS_MNEMONIC_ADD:
                if (!with_constant || !full) return t;
                t.offset += t.sign * n;
                t.low = 0;
                held.clear();
                continue;
            case ZYDIS_MNEMONIC_INC: case ZYDIS_MNEMONIC_DEC:
                if (!full) return t;
                t.offset += m == ZYDIS_MNEMONIC_INC ? t.sign : 0u - t.sign;
                t.low = 0;
                held.clear();
                continue;
            case ZYDIS_MNEMONIC_NEG:
                if (!full) return t;
                t.sign = 0u - t.sign;
                t.low = 0;
                held.clear();
                continue;
            case ZYDIS_MNEMONIC_LEA: {                  // lea ecx, [eax - 3]
                const bool base = b.mem.base != ZYDIS_REGISTER_NONE, index = b.mem.index != ZYDIS_REGISTER_NONE;
                if (!full || base == index || (index && b.mem.scale != 1)) return t;
                t.offset += t.sign * uint32_t(b.mem.disp.value);
                t.low = 0;
                reg = whole(base ? b.mem.base : b.mem.index);
                continue;
            }
            case ZYDIS_MNEMONIC_AND:
                if (with_constant && n < kMostValues && n >= t.low) { t.high = n; t.since = k; }
                return t;
            case ZYDIS_MNEMONIC_SHR:
                if (with_constant && full && 0xFFFFFFFFu >> (n & 31) < kMostValues && 0xFFFFFFFFu >> (n & 31) >= t.low) { t.high = 0xFFFFFFFFu >> (n & 31); t.since = k; }
                return t;
            case ZYDIS_MNEMONIC_MOV: case ZYDIS_MNEMONIC_MOVZX: case ZYDIS_MNEMONIC_MOVSX:
                if (is_register(b)) {
                    if (is_high_byte(b)) return t;
                    reg = whole(b.reg.value);
                } else if (is_memory(b)) {
                    if (reads_table(program, b, t)) { t.loaded = k; return t; }
                    variable = &b;
                } else return t;
                if (b.size < 32) part = true;
                continue;
            default:
                if (i.d.meta.category == ZYDIS_CATEGORY_SETCC && t.low <= 1) { t.high = 1; t.since = k; return t; }
                break;
            }
        }
        if (variable ? disturbs(i, *variable) : writes_register(i, reg)) return t;
        if (changes_flags(i)) held.clear();
    }
    return t;
}

}  // namespace nue::legacy::x86::tool
