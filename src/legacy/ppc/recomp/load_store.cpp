// Loads and stores of one value, reservations, dcbz. Owner: package ppc-integer. Ported from src/legacy/x360/recomp/recompiler.cpp (docs/THIRD_PARTY_PPC.md).
//
// The forms with update write the address back. The address is kept first, because the register it comes from may be the one that is loaded; then the address wins, as
// on the processors, though the architecture forbids it. In these forms rA = 0 is register 0 and not the number: also forbidden, and also what the processors do.
// On the Cell the register gets all 64 bits of the sum; memory is reached with the low 32.
#include "recomp/emitter.hpp"

#include <array>

namespace nue::legacy::ppc::tool {

bool emit_string(Emitter& e);           // string.cpp: lmw stmw lswi stswi lswx stswx

namespace {
enum class Value : uint8_t { Zero, Sign, Reversed, Single, Double, Low };       // Low: the low word of a floating-point register (stfiwx)
enum Form : uint8_t { D = 0, X = 1, Ds = 2, Update = 4, Store = 8 };
struct Access { Op op; Value value; uint8_t bits, form; };

constexpr Access kAccesses[] = {
    {Op::lbz, Value::Zero, 8, D}, {Op::lbzu, Value::Zero, 8, D | Update}, {Op::lbzx, Value::Zero, 8, X}, {Op::lbzux, Value::Zero, 8, X | Update},
    {Op::lhz, Value::Zero, 16, D}, {Op::lhzu, Value::Zero, 16, D | Update}, {Op::lhzx, Value::Zero, 16, X}, {Op::lhzux, Value::Zero, 16, X | Update},
    {Op::lha, Value::Sign, 16, D}, {Op::lhau, Value::Sign, 16, D | Update}, {Op::lhax, Value::Sign, 16, X}, {Op::lhaux, Value::Sign, 16, X | Update},
    {Op::lwz, Value::Zero, 32, D}, {Op::lwzu, Value::Zero, 32, D | Update}, {Op::lwzx, Value::Zero, 32, X}, {Op::lwzux, Value::Zero, 32, X | Update},
    {Op::lwa, Value::Sign, 32, Ds}, {Op::lwax, Value::Sign, 32, X}, {Op::lwaux, Value::Sign, 32, X | Update},
    {Op::ld, Value::Zero, 64, Ds}, {Op::ldu, Value::Zero, 64, Ds | Update}, {Op::ldx, Value::Zero, 64, X}, {Op::ldux, Value::Zero, 64, X | Update},
    {Op::lhbrx, Value::Reversed, 16, X}, {Op::lwbrx, Value::Reversed, 32, X}, {Op::ldbrx, Value::Reversed, 64, X},
    {Op::lfs, Value::Single, 32, D}, {Op::lfsu, Value::Single, 32, D | Update}, {Op::lfsx, Value::Single, 32, X}, {Op::lfsux, Value::Single, 32, X | Update},
    {Op::lfd, Value::Double, 64, D}, {Op::lfdu, Value::Double, 64, D | Update}, {Op::lfdx, Value::Double, 64, X}, {Op::lfdux, Value::Double, 64, X | Update},

    {Op::stb, Value::Zero, 8, Store | D}, {Op::stbu, Value::Zero, 8, Store | D | Update}, {Op::stbx, Value::Zero, 8, Store | X}, {Op::stbux, Value::Zero, 8, Store | X | Update},
    {Op::sth, Value::Zero, 16, Store | D}, {Op::sthu, Value::Zero, 16, Store | D | Update}, {Op::sthx, Value::Zero, 16, Store | X}, {Op::sthux, Value::Zero, 16, Store | X | Update},
    {Op::stw, Value::Zero, 32, Store | D}, {Op::stwu, Value::Zero, 32, Store | D | Update}, {Op::stwx, Value::Zero, 32, Store | X}, {Op::stwux, Value::Zero, 32, Store | X | Update},
    {Op::std, Value::Zero, 64, Store | Ds}, {Op::stdu, Value::Zero, 64, Store | Ds | Update}, {Op::stdx, Value::Zero, 64, Store | X}, {Op::stdux, Value::Zero, 64, Store | X | Update},
    {Op::sthbrx, Value::Reversed, 16, Store | X}, {Op::stwbrx, Value::Reversed, 32, Store | X}, {Op::stdbrx, Value::Reversed, 64, Store | X},
    {Op::stfs, Value::Single, 32, Store | D}, {Op::stfsu, Value::Single, 32, Store | D | Update}, {Op::stfsx, Value::Single, 32, Store | X}, {Op::stfsux, Value::Single, 32, Store | X | Update},
    {Op::stfd, Value::Double, 64, Store | D}, {Op::stfdu, Value::Double, 64, Store | D | Update}, {Op::stfdx, Value::Double, 64, Store | X}, {Op::stfdux, Value::Double, 64, Store | X | Update},
    {Op::stfiwx, Value::Low, 32, Store | X},
};
const Access* find(Op op) {
    static const auto table = [] {
        std::array<const Access*, size_t(Op::count)> t{};
        for (const Access& a : kAccesses) t[size_t(a.op)] = &a;
        return t;
    }();
    return table[size_t(op)];
}

std::string plain_address(const Emitter& e, uint32_t form) {
    if (form & X) return e.indexed();
    return form & Ds ? e.address(e.i.ds()) : e.address();
}
std::string sum_for_update(const Emitter& e, uint32_t form) {
    const char* part = e.full_unsigned();
    const std::string left = fmt::format("{}.{} + ", e.r(e.i.ra()), part);
    if (form & X) return left + fmt::format("{}.{}", e.r(e.i.rb()), part);
    return left + (form & Ds ? fmt::format("{}", e.i.ds()) : e.immediate());
}

void load(Emitter& e, const Access& a, const std::string& at) {
    const std::string raw = fmt::format("PPC_LOAD_U{}({})", int(a.bits), at);
    const uint32_t to = e.i.rd();
    switch (a.value) {
        case Value::Sign: e.line("{}.s64 = int{}_t({});", e.r(to), int(a.bits), raw); break;
        case Value::Reversed: e.line("{}.u64 = __builtin_bswap{}({});", e.r(to), int(a.bits), raw); break;
        case Value::Single:                                             // the 750 family puts a single into both halves, a double into the first
            if (e.cpu.paired) e.line("{0}.ps1 = {0}.f64 = ppc_from_single({1});", e.f(to), raw);
            else e.line("{}.f64 = ppc_from_single({});", e.f(to), raw);
            break;
        case Value::Double: e.line("{}.u64 = {};", e.f(to), raw); break;
        default: e.line("{}.u64 = {};", e.r(to), raw); break;
    }
}
void store(Emitter& e, const Access& a, const std::string& at) {
    const uint32_t from = e.i.rd();
    std::string value;
    switch (a.value) {
        case Value::Reversed: value = fmt::format("__builtin_bswap{0}({1}.u{0})", int(a.bits), e.r(from)); break;
        case Value::Single: value = fmt::format("ppc_to_single({}.f64)", e.f(from)); break;
        case Value::Double: value = e.f(from) + ".u64"; break;
        case Value::Low: value = e.f(from) + ".u32"; break;
        default: value = fmt::format("{}.u{}", e.r(from), int(a.bits)); break;
    }
    if (e.unit.pipe_stores.contains(e.i.address)) e.line("PPC_PIPE_U{}({});", int(a.bits), value);
    else e.line("PPC_STORE_U{}({}, {});", int(a.bits), at, value);
}

// lwarx takes a reservation of the bytes it reads and stwcx. stores only while it lasts; CR0 says whether it did. Both are functions of memory.h: the result of
// stwcx. is written to ctx.cr0 in there, which a pass that keeps CR0 somewhere else has to know.
bool emit_reservation(Emitter& e) {
    switch (e.i.op) {
        case Op::lwarx: e.line("{}.u64 = ppc_load_reserved<uint32_t>(ctx, base, {});", e.r(e.i.rd()), e.indexed()); return true;
        case Op::ldarx: e.line("{}.u64 = ppc_load_reserved<uint64_t>(ctx, base, {});", e.r(e.i.rd()), e.indexed()); return true;
        case Op::stwcx_rc: e.line("ppc_store_conditional<uint32_t>(ctx, base, {}, {}.u32);", e.indexed(), e.r(e.i.rd())); return true;
        case Op::stdcx_rc: e.line("ppc_store_conditional<uint64_t>(ctx, base, {}, {}.u64);", e.indexed(), e.r(e.i.rd())); return true;
        default: return false;
    }
}
}  // namespace

bool emit_load_store(Emitter& e) {
    if (const Access* a = find(e.i.op)) {
        const auto access = [&](const std::string& at) { a->form & Store ? store(e, *a, at) : load(e, *a, at); };
        if (a->form & Update) {
            e.line("{{ const {} ea = {};", e.cpu.mode64 ? "uint64_t" : "uint32_t", sum_for_update(e, a->form));
            access("ea");
            e.line("{}.u64 = ea; }}", e.r(e.i.ra()));
        } else access(plain_address(e, a->form));
        return true;
    }
    if (e.i.op == Op::dcbz || e.i.op == Op::dcbzl) {                    // dcbz_l of the 750 family goes with the paired singles
        e.line("PPC_ZERO_BLOCK({}, {});", e.cpu.dcbz_bytes, e.indexed());
        return true;
    }
    return emit_reservation(e) || emit_string(e);
}

}  // namespace nue::legacy::ppc::tool
