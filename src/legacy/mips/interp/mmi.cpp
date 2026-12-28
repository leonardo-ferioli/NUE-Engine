// The Emotion Engine's parallel operations on 128 bits, by the tables of the processor: each of the four sub-groups has 32 places, chosen by the sa field. What an operation does is in ops/mmi.hpp, under its name. The
// recompiler's side: emit/mmi*.cpp.
#include "frame.hpp"
#include "nue_legacy/mips/ops/mmi.hpp"

namespace nue::legacy::mips::interp {

namespace {

namespace own = ops::mmi;

using Two = Reg128 (*)(const Reg128& a, const Reg128& b);                                        // of rs and rt
using One = Reg128 (*)(const Reg128& b);                                                          // of rt
using Accumulated = Reg128 (*)(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b);         // these also write HI and LO, whether there is an rd or not
using Divided = void (*)(Reg128& hi, Reg128& lo, const Reg128& a, const Reg128& b);

struct Place {
    Two two = nullptr;
    One one = nullptr;
    Accumulated accumulated = nullptr;
    Divided divided = nullptr;
    constexpr Place() = default;
    constexpr Place(Two f) : two(f) {}
    constexpr Place(One f) : one(f) {}
    constexpr Place(Accumulated f) : accumulated(f) {}
    constexpr Place(Divided f) : divided(f) {}
};

// The shifts by a register have the value in rt and the amounts in rs.
Reg128 psllvw(const Reg128& a, const Reg128& b) { return own::psllvw(b, a); }
Reg128 psrlvw(const Reg128& a, const Reg128& b) { return own::psrlvw(b, a); }
Reg128 psravw(const Reg128& a, const Reg128& b) { return own::psravw(b, a); }

constexpr Place kGroups[4][32] = {
    {   // MMI0, function 0x08
        own::paddw, own::psubw, own::pcgtw, own::pmaxw, own::paddh, own::psubh, own::pcgth, own::pmaxh, own::paddb, own::psubb, own::pcgtb, {}, {}, {}, {}, {},
        own::paddsw, own::psubsw, own::pextlw, own::ppacw, own::paddsh, own::psubsh, own::pextlh, own::ppach, own::paddsb, own::psubsb, own::pextlb, own::ppacb, {}, {}, own::pext5, own::ppac5,
    },
    {   // MMI1, function 0x28. The last place that is taken is qfsrv, which also looks at the shift amount register
        {}, own::pabsw, own::pceqw, own::pminw, own::padsbh, own::pabsh, own::pceqh, own::pminh, {}, {}, own::pceqb, {}, {}, {}, {}, {},
        own::padduw, own::psubuw, own::pextuw, {}, own::padduh, own::psubuh, own::pextuh, {}, own::paddub, own::psubub, own::pextub, {}, {}, {}, {}, {},
    },
    {   // MMI2, function 0x09. 8 and 9 are pmfhi and pmflo
        own::pmaddw, {}, psllvw, psrlvw, own::pmsubw, {}, {}, {}, {}, {}, own::pinth, {}, own::pmultw, own::pdivw, own::pcpyld, {},
        own::pmaddh, own::phmadh, own::pand, own::pxor, own::pmsubh, own::phmsbh, {}, {}, {}, {}, own::pexeh, own::prevh, own::pmulth, own::pdivbw, own::pexew, own::prot3w,
    },
    {   // MMI3, function 0x29. 8 and 9 are pmthi and pmtlo
        own::pmadduw, {}, {}, psravw, {}, {}, {}, {}, {}, {}, own::pinteh, {}, own::pmultuw, own::pdivuw, own::pcpyud, {},
        {}, {}, own::por, own::pnor, {}, {}, {}, {}, {}, {}, own::pexch, own::pcpyh, {}, {}, own::pexcw, {},
    },
};

bool in_group(Frame<R5900Context>& f, unsigned group) {
    R5900Context& ctx = f.ctx;
    const unsigned rd = f.word.rd(), index = f.word.sa();
    const Reg128 a = ctx.r[f.word.rs()], b = ctx.r[f.word.rt()];
    const auto result = [&](const Reg128& v) { if (rd) ctx.r[rd] = v; return true; };
    const Place& place = kGroups[group][index];
    if (place.two) return result(place.two(a, b));
    if (place.one) return result(place.one(b));
    if (place.accumulated) return result(place.accumulated(ctx.hi, ctx.lo, a, b));
    if (place.divided) { place.divided(ctx.hi, ctx.lo, a, b); return true; }
    if (group == 1 && index == 0x1B) return result(own::qfsrv(a, b, ctx.sa));
    if (group == 2 && index == 0x08) return result(ctx.hi);
    if (group == 2 && index == 0x09) return result(ctx.lo);
    if (group == 3 && index == 0x08) { ctx.hi = a; return true; }
    if (group == 3 && index == 0x09) { ctx.lo = a; return true; }
    return false;
}

}  // namespace

bool parallel(Frame<R5900Context>& f) {
    const Word w = f.word;
    if (w.op() != 0x1C) return false;
    R5900Context& ctx = f.ctx;
    const Reg128 b = ctx.r[w.rt()];
    const auto result = [&](const Reg128& v) { if (w.rd()) ctx.r[w.rd()] = v; return true; };
    switch (w.function()) {
    case 0x08: return in_group(f, 0);
    case 0x28: return in_group(f, 1);
    case 0x09: return in_group(f, 2);
    case 0x29: return in_group(f, 3);
    case 0x30:                                                                                    // rd from HI and LO, in the arrangement that the name says
        switch (w.sa()) {
        case 0x00: return result(own::pmfhl_lw(ctx.hi, ctx.lo));
        case 0x01: return result(own::pmfhl_uw(ctx.hi, ctx.lo));
        case 0x02: return result(own::pmfhl_slw(ctx.hi, ctx.lo));
        case 0x03: return result(own::pmfhl_lh(ctx.hi, ctx.lo));
        case 0x04: return result(own::pmfhl_sh(ctx.hi, ctx.lo));
        default: return false;
        }
    case 0x31:
        if (w.sa() != 0) return false;
        own::pmthl_lw(ctx.hi, ctx.lo, ctx.r[w.rs()]);
        return true;
    case 0x34: return result(own::psllh(b, w.sa()));
    case 0x36: return result(own::psrlh(b, w.sa()));
    case 0x37: return result(own::psrah(b, w.sa()));
    case 0x3C: return result(own::psllw(b, w.sa()));
    case 0x3E: return result(own::psrlw(b, w.sa()));
    case 0x3F: return result(own::psraw(b, w.sa()));
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
