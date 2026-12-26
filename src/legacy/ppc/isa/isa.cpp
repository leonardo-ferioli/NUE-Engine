#include "isa/isa.hpp"

#include <array>
#include <bit>
#include <cstdio>
#include <vector>

namespace nue::legacy::ppc::tool {
namespace {
constexpr FieldInfo kFields[] = {
    {"", Kind::Number, false, 0, {}},
#define PPC_FIELD(id, name, kind, sign, shift, ...) {name, Kind::kind, sign, shift, {__VA_ARGS__}},
#define PPC_OP(...)
#include "ops.inc"
#undef PPC_OP
#undef PPC_FIELD
};

template <class... F> constexpr OpInfo op_info(const char* name, uint32_t mask, uint32_t pattern, Ext ext, uint32_t modifiers, F... operands) {
    return OpInfo{name, mask, pattern, ext, uint8_t(modifiers), {operands...}};
}
constexpr std::array<OpInfo, size_t(Op::count)> make_ops() {
    using enum Field;
    return {OpInfo{"(invalid)", 0, 0, Ext::Base, 0, {}},
#define PPC_FIELD(...)
#define PPC_OP(id, name, mask, pattern, ext, modifiers, ...) op_info(name, mask, pattern, Ext::ext, modifiers __VA_OPT__(,) __VA_ARGS__),
#include "ops.inc"
#undef PPC_OP
#undef PPC_FIELD
    };
}
constexpr std::array<OpInfo, size_t(Op::count)> kOps = make_ops();

constexpr Profile kProfiles[] = {
    {Cpu::Cell, "cell", "CELL", true, true, true, false, false, false, 128, 20},
    {Cpu::Gekko, "gekko", "GEKKO", false, false, false, true, true, false, 32, 32},
    {Cpu::Broadway, "broadway", "BROADWAY", false, false, false, true, true, false, 32, 32},
    {Cpu::Espresso, "espresso", "ESPRESSO", false, false, false, true, false, true, 32, 32},
};

// The instructions of each primary opcode, the ones with most fixed bits first: dcbzl is a dcbz with one more bit.
using Buckets = std::array<std::vector<Op>, 64>;
Buckets make_buckets() {
    Buckets b;
    for (size_t i = 1; i < kOps.size(); ++i) {
        auto& list = b[kOps[i].pattern >> 26];
        size_t at = 0;
        while (at < list.size() && std::popcount(kOps[size_t(list[at])].mask) >= std::popcount(kOps[i].mask)) ++at;
        list.insert(list.begin() + ptrdiff_t(at), Op(i));
    }
    return b;
}
}  // namespace

const Profile& profile(Cpu cpu) { return kProfiles[size_t(cpu)]; }
const Profile* find_profile(const std::string& name) {
    for (const Profile& p : kProfiles) if (name == p.name) return &p;
    return nullptr;
}
const OpInfo& info(Op op) { return kOps[size_t(op)]; }
const FieldInfo& info(Field field) { return kFields[size_t(field)]; }

Insn decode(uint32_t word, uint32_t address, const Profile& cpu) {
    static const Buckets buckets = make_buckets();
    Insn i{word, address, Op::invalid};
    for (const Op op : buckets[word >> 26]) {
        const OpInfo& o = kOps[size_t(op)];
        if ((word & o.mask) == o.pattern && cpu.has(o.ext)) { i.op = op; break; }
    }
    return i;
}

int32_t Insn::operand(Field f) const {
    const FieldInfo& d = info(f);
    uint32_t value = 0, width = 0;
    for (const auto& p : d.part) {
        if (p.last == p.first) break;
        value = value << (p.last - p.first) | bits(p.first, p.last);
        width += uint32_t(p.last - p.first);
    }
    if (d.sign) value = uint32_t(int32_t(value << (32 - width)) >> (32 - width));
    return int32_t(value << d.shift);
}

uint32_t encode(Op op, std::initializer_list<int32_t> operands, uint32_t modifiers) {
    const OpInfo& o = info(op);
    uint32_t word = o.pattern;
    size_t index = 0;
    for (const int32_t operand : operands) {
        if (index >= 6 || o.operands[index] == Field::none) break;
        const FieldInfo& d = info(o.operands[index++]);
        uint32_t value = uint32_t(operand >> d.shift);
        size_t parts = 0;
        while (parts < 3 && d.part[parts].last != d.part[parts].first) ++parts;
        while (parts-- > 0) {                                                // the last part holds the low bits
            const uint32_t size = uint32_t(d.part[parts].last - d.part[parts].first);
            word |= (value & ((1u << size) - 1)) << (32 - d.part[parts].last);
            value >>= size;
        }
    }
    const uint32_t on = modifiers & o.modifiers;
    if (on & kOe) word |= 1u << 10;
    if (on & (kRc | kLk)) word |= 1;
    if (on & kAa) word |= 2;
    if (on & kRcAv) word |= 1u << 10;
    if (on & kRc128) word |= 1u << 6;
    if (on & kT) word |= 1u << 25;
    return word;
}

std::string text(const Insn& i) {
    if (i.op == Op::invalid) { char s[32]; std::snprintf(s, sizeof s, ".long 0x%08x", i.word); return s; }
    const OpInfo& o = info(i.op);
    std::string s = o.name;
    if ((o.modifiers & kOe) && i.overflow()) s += 'o';
    if ((o.modifiers & kLk) && i.link()) s += 'l';
    if ((o.modifiers & kAa) && i.absolute()) s += 'a';
    if (((o.modifiers & kRc) && i.record()) || ((o.modifiers & kRcAv) && i.record_vector())) s += '.';
    const char* separator = " ";
    for (size_t k = 0; k < 6 && o.operands[k] != Field::none; ++k) {
        const FieldInfo& f = info(o.operands[k]);
        const int32_t v = i.operand(o.operands[k]);
        char n[32];
        switch (f.kind) {
            case Kind::Gpr: std::snprintf(n, sizeof n, "r%d", v); break;
            case Kind::Fpr: std::snprintf(n, sizeof n, "f%d", v); break;
            case Kind::Vr: std::snprintf(n, sizeof n, "v%d", v); break;
            case Kind::CrField: std::snprintf(n, sizeof n, "cr%d", v); break;
            case Kind::Branch: std::snprintf(n, sizeof n, "0x%x", i.target()); break;
            default: std::snprintf(n, sizeof n, "%d", v); break;
        }
        const bool memory = f.kind == Kind::Offset && k + 1 < 6 && o.operands[k + 1] != Field::none && info(o.operands[k + 1]).kind == Kind::Gpr;
        s += separator;
        s += n;
        if (memory) { std::snprintf(n, sizeof n, "(r%d)", i.operand(o.operands[++k])); s += n; }
        separator = ", ";
    }
    return s;
}

}  // namespace nue::legacy::ppc::tool
