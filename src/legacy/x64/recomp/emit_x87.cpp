// nue_x64_recomp, family "x87": the x87 unit, which `long double` is on PlayStation 4. The code it writes calls the helpers of include/nue_legacy/x64/x64_x87.h; what they keep of the
// processor and what not: notes/x87.md.
//
// The encodings are regular, so the operands come from them and not from a list of forms. An instruction is one byte D8 to DF and a modrm byte. When that names memory, bits 1 and 2 of the
// first byte say what is there; else its low three bits are the register st(i), the other one is st(0), and bit 2 of the first byte says that st(i) gets the result.
#include "families.h"

namespace nue::x64recomp {
namespace {

unsigned register_of(const Emit& e) { return e.in.info.raw.modrm.rm; }
bool has_registers(const Emit& e) { return e.in.info.raw.modrm.mod == 3; }
int memory_of(const Emit& e) {
    for (unsigned i = 0; i < e.in.info.operand_count; ++i) if (e.is_memory(i)) return int(i);
    return -1;
}
void pop(Emit& e, bool pops) { if (pops) e.line("x64_st_pop(c);"); }

// A number in memory as a value of the unit: 16, 32 or 64 bits, an integer or a float.
std::string value_of(const Emit& e, unsigned i, bool integer) {
    const unsigned bits = e.bits(i);
    if (integer) return e.format("x64_f80_from_int(%s(%s))", Emit::type(bits, true), e.read(i).c_str());
    return e.format("x64_f80_from_f%u(%s)", bits, e.read(i).c_str());
}
bool is_integer(const Emit& e) { return (e.in.info.opcode & 2) != 0; }          // DA, DE and the others of integers, for arithmetic and compares

// fadd fmul fsub fsubr fdiv fdivr, with p and i.
bool emit_arithmetic(Emit& e) {
    static constexpr const char* kOperations[8] = {"X64_FADD", "X64_FMUL", nullptr, nullptr, "X64_FSUB", "X64_FSUB", "X64_FDIV", "X64_FDIV"};
    const unsigned what = e.in.info.raw.modrm.reg;
    if (!kOperations[what]) return false;                                       // fcom, fcomp
    const bool odd = what >= 4 && (what & 1);
    if (!has_registers(e)) {
        const int m = memory_of(e);
        if (m < 0) return false;
        e.line("x64_farith_with(c, %s, %s, %s);", kOperations[what], odd ? "true" : "false", value_of(e, unsigned(m), is_integer(e)).c_str());
        return true;
    }
    const bool other_way = (e.in.info.opcode & 4) != 0;                         // st(i) = ...; here sub and subr, div and divr have changed places
    const bool reversed = what >= 4 && odd != other_way;
    e.line("x64_farith(c, %s, %s, %u, %u);", kOperations[what], reversed ? "true" : "false", other_way ? register_of(e) : 0, other_way ? 0 : register_of(e));
    pop(e, e.in.info.opcode == 0xDE);
    return true;
}

bool emit_compare(Emit& e) {                           // fcom ficom fucom, with p and pp
    const ZydisMnemonic m = e.in.info.mnemonic;
    const bool quiet = m == ZYDIS_MNEMONIC_FUCOM || m == ZYDIS_MNEMONIC_FUCOMP || m == ZYDIS_MNEMONIC_FUCOMPP;
    const bool twice = m == ZYDIS_MNEMONIC_FCOMPP || m == ZYDIS_MNEMONIC_FUCOMPP;
    if (has_registers(e)) e.line("x64_fcom(c, %u, %s);", register_of(e), quiet ? "true" : "false");
    else {
        const int i = memory_of(e);
        if (i < 0) return false;
        e.line("x64_fcom_with(c, %s);", value_of(e, unsigned(i), is_integer(e)).c_str());
    }
    pop(e, twice || m == ZYDIS_MNEMONIC_FCOMP || m == ZYDIS_MNEMONIC_FUCOMP || m == ZYDIS_MNEMONIC_FICOMP);
    pop(e, twice);
    return true;
}
bool emit_compare_flags(Emit& e) {                     // fcomi fucomi, with p: the answer goes to the flags of the integer unit
    const ZydisMnemonic m = e.in.info.mnemonic;
    e.line("x64_fcomi(c, %u, %s, 0x%x);", register_of(e), m == ZYDIS_MNEMONIC_FUCOMI || m == ZYDIS_MNEMONIC_FUCOMIP ? "true" : "false", e.live());
    pop(e, m == ZYDIS_MNEMONIC_FCOMIP || m == ZYDIS_MNEMONIC_FUCOMIP);
    return true;
}

bool emit_load(Emit& e) {                              // fld fild
    if (has_registers(e)) { e.line("x64_fld_st(c, %u);", register_of(e)); return true; }
    const int i = memory_of(e);
    if (i < 0) return false;
    if (e.bits(unsigned(i)) == 80) e.line("x64_fld(c, x64_f80_load(%s));", e.address(unsigned(i)).c_str());
    else if (e.in.is(ZYDIS_MNEMONIC_FILD)) e.line("x64_fld(c, %s);", value_of(e, unsigned(i), true).c_str());
    else e.line("x64_fld_float(c, %s);", value_of(e, unsigned(i), false).c_str());
    return true;
}
bool emit_store(Emit& e) {                             // fst fstp, and fstpnce, an old encoding of fstp st(i) that does not mind an empty st(0)
    if (has_registers(e)) e.line("%s(c, %u);", e.in.is(ZYDIS_MNEMONIC_FSTPNCE) ? "x64_fst_st_unchecked" : "x64_fst_st", register_of(e));
    else {
        const int m = memory_of(e);
        if (m < 0) return false;
        const unsigned i = unsigned(m), bits = e.bits(i);
        if (bits == 80) e.line("x64_fst_f80(c, %s);", e.address(i).c_str());
        else e.write(i, e.format("x64_fst_float<%s>(c)", Emit::type(bits)));
    }
    pop(e, !e.in.is(ZYDIS_MNEMONIC_FST));
    return true;
}
bool emit_store_integer(Emit& e) {                     // fist fistp fisttp
    const int m = memory_of(e);
    if (m < 0) return false;
    const unsigned i = unsigned(m), bits = e.bits(i);
    e.write(i, e.format("%s(x64_%s<%s>(c))", Emit::type(bits), e.in.is(ZYDIS_MNEMONIC_FISTTP) ? "fisttp" : "fist", Emit::type(bits, true)));
    pop(e, !e.in.is(ZYDIS_MNEMONIC_FIST));
    return true;
}

bool emit_conditional(Emit& e) {                       // fcmovb and its kin
    static constexpr struct { ZydisMnemonic mnemonic; const char* condition; } kConditions[] = {
        {ZYDIS_MNEMONIC_FCMOVB, "c.cf"}, {ZYDIS_MNEMONIC_FCMOVNB, "!c.cf"}, {ZYDIS_MNEMONIC_FCMOVE, "c.zf"}, {ZYDIS_MNEMONIC_FCMOVNE, "!c.zf"},
        {ZYDIS_MNEMONIC_FCMOVBE, "c.cf || c.zf"}, {ZYDIS_MNEMONIC_FCMOVNBE, "!(c.cf || c.zf)"}, {ZYDIS_MNEMONIC_FCMOVU, "c.pf"}, {ZYDIS_MNEMONIC_FCMOVNU, "!c.pf"}};
    for (const auto& k : kConditions)
        if (e.in.is(k.mnemonic)) { e.line("x64_fcmov(c, %u, %s);", register_of(e), k.condition); return true; }
    return false;
}

bool emit_register(Emit& e) {                          // fxch ffree ffreep
    e.line("x64_%s(c, %u);", e.in.is(ZYDIS_MNEMONIC_FXCH) ? "fxch" : "ffree", register_of(e));
    pop(e, e.in.is(ZYDIS_MNEMONIC_FFREEP));
    return true;
}

// Whole areas of memory: the helper takes the address.
bool emit_area(Emit& e) {
    static constexpr struct { ZydisMnemonic mnemonic; const char* helper; bool environment, pops; } kAreas[] = {
        {ZYDIS_MNEMONIC_FBLD, "x64_fbld", false, false}, {ZYDIS_MNEMONIC_FBSTP, "x64_fbst", false, true}, {ZYDIS_MNEMONIC_FNSTENV, "x64_fnstenv", true, false},
        {ZYDIS_MNEMONIC_FLDENV, "x64_fldenv", true, false}, {ZYDIS_MNEMONIC_FNSAVE, "x64_fnsave", true, false}, {ZYDIS_MNEMONIC_FRSTOR, "x64_frstor", true, false}};
    const int i = memory_of(e);
    if (i < 0) return false;
    for (const auto& k : kAreas) {
        if (!e.in.is(k.mnemonic)) continue;
        const char* item = !k.environment ? "" : (e.in.info.attributes & ZYDIS_ATTRIB_HAS_OPERANDSIZE) != 0 ? "<uint16_t>" : "<uint32_t>";
        e.line("%s%s(c, %s);", k.helper, item, e.address(unsigned(i)).c_str());
        pop(e, k.pops);
        return true;
    }
    return false;
}

bool emit_control_word(Emit& e) {                      // fldcw fnstcw fnstsw, the last also to ax
    if (e.in.is(ZYDIS_MNEMONIC_FNSTSW) && has_registers(e)) { e.set_reg(ZYDIS_REGISTER_AX, "x64_fnstsw(c)"); return true; }
    const int i = memory_of(e);
    if (i < 0) return false;
    if (e.in.is(ZYDIS_MNEMONIC_FLDCW)) e.line("x64_fldcw(c, %s);", e.read(unsigned(i)).c_str());
    else e.write(unsigned(i), e.in.is(ZYDIS_MNEMONIC_FNSTCW) ? "c.fcw" : "x64_fnstsw(c)");
    return true;
}

// Those without operands. fwait has nothing to wait for, since an exception never stops the program; the three after it are orders to the 8087 and 80287 that later processors ignore.
struct Plain { ZydisMnemonic mnemonic; const char* code; };
constexpr Plain kPlain[] = {
    {ZYDIS_MNEMONIC_FWAIT, ""}, {ZYDIS_MNEMONIC_FNOP, ""}, {ZYDIS_MNEMONIC_FENI8087_NOP, ""}, {ZYDIS_MNEMONIC_FDISI8087_NOP, ""}, {ZYDIS_MNEMONIC_FSETPM287_NOP, ""},
    {ZYDIS_MNEMONIC_FCHS, "x64_fchs(c);"}, {ZYDIS_MNEMONIC_FABS, "x64_fabs(c);"}, {ZYDIS_MNEMONIC_FTST, "x64_ftst(c);"}, {ZYDIS_MNEMONIC_FXAM, "x64_fxam(c);"},
    {ZYDIS_MNEMONIC_FSQRT, "x64_fsqrt(c);"}, {ZYDIS_MNEMONIC_FRNDINT, "x64_frndint(c);"}, {ZYDIS_MNEMONIC_FSCALE, "x64_fscale(c);"}, {ZYDIS_MNEMONIC_FXTRACT, "x64_fxtract(c);"},
    {ZYDIS_MNEMONIC_FPREM, "x64_fprem(c, false);"}, {ZYDIS_MNEMONIC_FPREM1, "x64_fprem(c, true);"},
    {ZYDIS_MNEMONIC_FINCSTP, "x64_fincstp(c);"}, {ZYDIS_MNEMONIC_FDECSTP, "x64_fdecstp(c);"}, {ZYDIS_MNEMONIC_FNCLEX, "x64_fnclex(c);"}, {ZYDIS_MNEMONIC_FNINIT, "x64_fninit(c);"},
    {ZYDIS_MNEMONIC_FSIN, "x64_ftrig(c, X64_SIN);"}, {ZYDIS_MNEMONIC_FCOS, "x64_ftrig(c, X64_COS);"}, {ZYDIS_MNEMONIC_FSINCOS, "x64_ftrig(c, X64_SINCOS);"},
    {ZYDIS_MNEMONIC_FPTAN, "x64_ftrig(c, X64_TAN);"}, {ZYDIS_MNEMONIC_FPATAN, "x64_fpatan(c);"}, {ZYDIS_MNEMONIC_F2XM1, "x64_f2xm1(c);"}, {ZYDIS_MNEMONIC_FYL2X, "x64_fyl2x(c);"},
    {ZYDIS_MNEMONIC_FYL2XP1, "x64_fyl2xp1(c);"},
    // The constants that are not exact: exponent, the first 64 bits, and whether the 65th is set.
    {ZYDIS_MNEMONIC_FLD1, "x64_fld(c, kX64F80Unit);"}, {ZYDIS_MNEMONIC_FLDZ, "x64_fld(c, X64F80{});"},
    {ZYDIS_MNEMONIC_FLDL2T, "x64_fld_constant(c, 0x4000, 0xD49A784BCD1B8AFEull, false);"}, {ZYDIS_MNEMONIC_FLDL2E, "x64_fld_constant(c, 0x3FFF, 0xB8AA3B295C17F0BBull, true);"},
    {ZYDIS_MNEMONIC_FLDPI, "x64_fld_constant(c, 0x4000, 0xC90FDAA22168C234ull, true);"}, {ZYDIS_MNEMONIC_FLDLG2, "x64_fld_constant(c, 0x3FFD, 0x9A209A84FBCFF798ull, true);"},
    {ZYDIS_MNEMONIC_FLDLN2, "x64_fld_constant(c, 0x3FFE, 0xB17217F7D1CF79ABull, true);"},
};
bool emit_plain(Emit& e) {
    for (const Plain& p : kPlain) {
        if (!e.in.is(p.mnemonic)) continue;
        if (*p.code) e.line("%s", p.code);
        return true;
    }
    return false;
}

}  // namespace

void register_x87(Registry& r) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FADD, ZYDIS_MNEMONIC_FADDP, ZYDIS_MNEMONIC_FIADD, ZYDIS_MNEMONIC_FMUL, ZYDIS_MNEMONIC_FMULP, ZYDIS_MNEMONIC_FIMUL, ZYDIS_MNEMONIC_FSUB,
                                  ZYDIS_MNEMONIC_FSUBP, ZYDIS_MNEMONIC_FISUB, ZYDIS_MNEMONIC_FSUBR, ZYDIS_MNEMONIC_FSUBRP, ZYDIS_MNEMONIC_FISUBR, ZYDIS_MNEMONIC_FDIV, ZYDIS_MNEMONIC_FDIVP,
                                  ZYDIS_MNEMONIC_FIDIV, ZYDIS_MNEMONIC_FDIVR, ZYDIS_MNEMONIC_FDIVRP, ZYDIS_MNEMONIC_FIDIVR})
        r.add(m, &emit_arithmetic);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FCOM, ZYDIS_MNEMONIC_FCOMP, ZYDIS_MNEMONIC_FCOMPP, ZYDIS_MNEMONIC_FUCOM, ZYDIS_MNEMONIC_FUCOMP, ZYDIS_MNEMONIC_FUCOMPP, ZYDIS_MNEMONIC_FICOM,
                                  ZYDIS_MNEMONIC_FICOMP})
        r.add(m, &emit_compare);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FCOMI, ZYDIS_MNEMONIC_FCOMIP, ZYDIS_MNEMONIC_FUCOMI, ZYDIS_MNEMONIC_FUCOMIP}) r.add(m, &emit_compare_flags);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FLD, ZYDIS_MNEMONIC_FILD}) r.add(m, &emit_load);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FST, ZYDIS_MNEMONIC_FSTP, ZYDIS_MNEMONIC_FSTPNCE}) r.add(m, &emit_store);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FIST, ZYDIS_MNEMONIC_FISTP, ZYDIS_MNEMONIC_FISTTP}) r.add(m, &emit_store_integer);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FCMOVB, ZYDIS_MNEMONIC_FCMOVNB, ZYDIS_MNEMONIC_FCMOVE, ZYDIS_MNEMONIC_FCMOVNE, ZYDIS_MNEMONIC_FCMOVBE, ZYDIS_MNEMONIC_FCMOVNBE,
                                  ZYDIS_MNEMONIC_FCMOVU, ZYDIS_MNEMONIC_FCMOVNU})
        r.add(m, &emit_conditional);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FXCH, ZYDIS_MNEMONIC_FFREE, ZYDIS_MNEMONIC_FFREEP}) r.add(m, &emit_register);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FBLD, ZYDIS_MNEMONIC_FBSTP, ZYDIS_MNEMONIC_FNSTENV, ZYDIS_MNEMONIC_FLDENV, ZYDIS_MNEMONIC_FNSAVE, ZYDIS_MNEMONIC_FRSTOR}) r.add(m, &emit_area);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FLDCW, ZYDIS_MNEMONIC_FNSTCW, ZYDIS_MNEMONIC_FNSTSW}) r.add(m, &emit_control_word);
    for (const Plain& p : kPlain) r.add(p.mnemonic, &emit_plain);
}

}  // namespace nue::x64recomp
