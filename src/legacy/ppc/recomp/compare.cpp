// Comparisons and the condition register. Owner: package ppc-integer. Ported from src/legacy/x360/recomp/recompiler.cpp (docs/THIRD_PARTY_PPC.md).
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

void compare(Emitter& e, bool is_signed, const std::string* immediate) {
    const Insn& i = e.i;
    const int bits = i.l() && e.cpu.doublewords ? 64 : 32;              // the 750 family has no doublewords and ignores L
    const char* sign = is_signed ? "" : "u";
    const char part = is_signed ? 's' : 'u';
    const std::string right = immediate ? *immediate : fmt::format("{}.{}{}", e.r(i.rb()), part, bits);
    e.line("{}.compare<{}int{}_t>({}.{}{}, {}, {});", e.cr(i.crfd()), sign, bits, e.r(i.ra()), part, bits, right, e.xer());
}

// crbD = crbA op crbB. The bits are bytes of 0 or 1, and the right side is read before the left one is written, so any of the three may be the same.
void combine(Emitter& e, const char* op, bool not_right = false, bool not_result = false) {
    const std::string to = e.cr_bit(e.i.rd()), a = e.cr_bit(e.i.ra()), b = e.cr_bit(e.i.rb());
    if (e.i.ra() == e.i.rb()) {                                         // crclr, crset, crmove, crnot
        const bool alike = *op == '&' || *op == '|';                    // x & x, x | x
        const bool constant = alike ? not_right : true, one = alike ? (*op == '|') : (*op == '=');
        if (constant) e.line("{} = {};", to, one ? 1 : 0);
        else if (not_result) e.line("{} = !{};", to, a);
        else if (to != a) e.line("{} = {};", to, a);
        return;
    }
    const std::string value = fmt::format("{} {} {}{}", a, op, not_right ? "!" : "", b);
    if (not_result) e.line("{} = !({});", to, value);
    else e.line("{} = {};", to, value);
}

// Field 0 is the highest of the eight.
void to_fields(Emitter& e, uint32_t mask) {
    for (uint32_t n = 0; n < 8; ++n)
        if (mask & (0x80u >> n)) e.line("{}.set({}.u32{});", e.cr(n), e.r(e.i.rd()), n == 7 ? std::string() : fmt::format(" >> {}", 28 - 4 * n));
}
void from_fields(Emitter& e, uint32_t mask) {
    std::string value;
    for (uint32_t n = 0; n < 8; ++n)
        if (mask & (0x80u >> n)) value += fmt::format("{}{}.get(){}", value.empty() ? "" : " | ", e.cr(n), n == 7 ? std::string() : fmt::format(" << {}", 28 - 4 * n));
    e.line("{}.u64 = {};", e.r(e.i.rd()), value.empty() ? "0" : value);
}
}  // namespace

bool emit_compare(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::cmp: compare(e, true, nullptr); return true;
        case Op::cmpl: compare(e, false, nullptr); return true;
        case Op::cmpi: { const std::string value = e.immediate(); compare(e, true, &value); return true; }
        case Op::cmpli: {
            const std::string value = e.unit.immediates.contains(i.address) ? fmt::format("uint16_t({})", e.immediate()) : fmt::format("{}", i.uimm());
            compare(e, false, &value);
            return true;
        }
        case Op::crand: combine(e, "&"); return true;
        case Op::crandc: combine(e, "&", true); return true;
        case Op::creqv: combine(e, "=="); return true;
        case Op::crnand: combine(e, "&", false, true); return true;
        case Op::crnor: combine(e, "|", false, true); return true;
        case Op::cror: combine(e, "|"); return true;
        case Op::crorc: combine(e, "|", true); return true;
        case Op::crxor: combine(e, "^"); return true;
        case Op::mcrf: if (i.crfd() != i.crfs()) e.line("{} = {};", e.cr(i.crfd()), e.cr(i.crfs())); return true;
        case Op::mcrxr:                                                 // the first four bits of XER, which it clears
            e.line("{}.set({}.get() >> 28);", e.cr(i.crfd()), e.xer());
            e.line("{0}.so = 0; {0}.ov = 0; {0}.ca = 0;", e.xer());
            return true;
        case Op::mfcr: from_fields(e, 0xFF); return true;
        case Op::mfocrf: from_fields(e, i.bits(12, 20)); return true;   // one field in its own place. The rest is undefined in the architecture: 0 here
        case Op::mtcrf:
        case Op::mtocrf: to_fields(e, i.bits(12, 20)); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
