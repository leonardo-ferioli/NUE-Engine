// nue_x64_recomp, family "integer": mov lea add adc sub sbb cmp and or xor test inc dec neg not mul imul div idiv movzx movsx movsxd xchg cmovcc setcc cbw cwde cdqe
// cwd cdq cqo bswap movbe movnti xlatb lahf sahf clc stc cmc cld std. The other families are written after this one. Helpers: x64_flags.h.
//
// Forms with the lock prefix, and xchg with memory, answer false: they are the atomic family's.
#include "families.h"

namespace nue::x64recomp {
namespace {

// Both operands are general registers, memory or immediates (not a segment or a control register, which mov also takes).
bool general(const Emit& e) {
    for (unsigned i = 0; i < e.count(); ++i) {
        if (!e.is_register(i)) continue;
        const ZydisRegisterClass k = ZydisRegisterGetClass(e.operand(i).reg.value);
        if (k != ZYDIS_REGCLASS_GPR8 && k != ZYDIS_REGCLASS_GPR16 && k != ZYDIS_REGCLASS_GPR32 && k != ZYDIS_REGCLASS_GPR64) return false;
    }
    return true;
}

bool emit_mov(Emit& e) {
    if (!general(e)) return false;
    e.write(0, e.read(1, e.bits(0)));
    return true;
}
bool emit_movsx(Emit& e) { e.write(0, e.read_signed(1, e.bits(0))); return true; }
bool emit_lea(Emit& e) { e.write(0, e.address(1, false)); return true; }

// dst = helper(dst, src), with the flags somebody reads.
bool arithmetic(Emit& e, const char* helper, bool keeps_result) {
    if (e.locked()) return false;
    const char* t = Emit::type(e.bits(0));
    e.line("{ const %s a = %s, b = %s;", t, e.read(0).c_str(), e.read(1, e.bits(0)).c_str());
    const std::string result = e.format("%s<%s>(c, a, b, 0x%x)", helper, t, e.live());
    if (keeps_result) e.write(0, result);
    else e.line("%s;", result.c_str());
    e.line("}");
    return true;
}
bool emit_add(Emit& e) { return arithmetic(e, "x64_add", true); }
bool emit_adc(Emit& e) { return arithmetic(e, "x64_adc", true); }
bool emit_sub(Emit& e) { return arithmetic(e, "x64_sub", true); }
bool emit_sbb(Emit& e) { return arithmetic(e, "x64_sbb", true); }
bool emit_and(Emit& e) { return arithmetic(e, "x64_and", true); }
bool emit_or(Emit& e) { return arithmetic(e, "x64_or", true); }
bool emit_xor(Emit& e) { return arithmetic(e, "x64_xor", true); }
bool emit_cmp(Emit& e) { return arithmetic(e, "x64_sub", false); }
bool emit_test(Emit& e) { return arithmetic(e, "x64_and", false); }

bool one_operand(Emit& e, const char* helper) {
    if (e.locked()) return false;
    const char* t = Emit::type(e.bits(0));
    e.line("{ const %s a = %s;", t, e.read(0).c_str());
    e.write(0, e.format("%s<%s>(c, a, 0x%x)", helper, t, e.live()));
    e.line("}");
    return true;
}
bool emit_inc(Emit& e) { return one_operand(e, "x64_inc"); }
bool emit_dec(Emit& e) { return one_operand(e, "x64_dec"); }
bool emit_neg(Emit& e) { return one_operand(e, "x64_neg"); }
bool emit_not(Emit& e) {
    if (e.locked()) return false;
    e.write(0, e.format("%s(~%s)", Emit::type(e.bits(0)), e.read(0).c_str()));
    return true;
}

bool emit_mul(Emit& e) { e.line("x64_mul<%s>(c, %s, 0x%x);", Emit::type(e.bits(0)), e.read(0).c_str(), e.live()); return true; }
bool emit_imul(Emit& e) {
    const unsigned bits = e.bits(0);
    if (e.count() == 1) { e.line("x64_imul_pair<%s>(c, %s, 0x%x);", Emit::type(bits), e.read(0).c_str(), e.live()); return true; }
    const unsigned a = e.count() == 3 ? 1 : 0, b = a + 1;
    e.write(0, e.format("x64_imul<%s>(c, %s, %s, 0x%x)", Emit::type(bits), e.read(a, bits).c_str(), e.read(b, bits).c_str(), e.live()));
    return true;
}
bool divide(Emit& e, const char* helper) { e.line("%s<%s>(c, %s, %s);", helper, Emit::type(e.bits(0)), e.read(0).c_str(), e.image(e.in.rva).c_str()); return true; }
bool emit_div(Emit& e) { return divide(e, "x64_div"); }
bool emit_idiv(Emit& e) { return divide(e, "x64_idiv"); }

bool emit_xchg(Emit& e) {
    if (e.locked()) return false;
    const char* t = Emit::type(e.bits(0));
    e.line("{ const %s a = %s, b = %s;", t, e.read(0).c_str(), e.read(1).c_str());
    e.write(0, "b");
    e.write(1, "a");
    e.line("}");
    return true;
}
bool emit_cmov(Emit& e) {                              // memory is read whatever the condition says, and a 32-bit register loses its upper half either way
    const char* t = Emit::type(e.bits(0));
    e.line("{ const %s a = %s, b = %s;", t, e.read(0).c_str(), e.read(1).c_str());
    e.write(0, e.format("%s ? b : a", condition_of(e.in.info.mnemonic)));
    e.line("}");
    return true;
}
bool emit_setcc(Emit& e) { e.write(0, e.format("uint8_t(%s ? 1 : 0)", condition_of(e.in.info.mnemonic))); return true; }

bool emit_bswap(Emit& e) {
    if (e.bits(0) != 32 && e.bits(0) != 64) return false;          // undefined for 16 bits
    e.write(0, e.format("__builtin_bswap%u(%s)", e.bits(0), e.read(0).c_str()));
    return true;
}
bool emit_movbe(Emit& e) { e.write(0, e.format("__builtin_bswap%u(%s)", e.bits(0), e.read(1).c_str())); return true; }
bool emit_xlatb(Emit& e) { e.line("x64_set8(c.r[0], X64_LOAD(uint8_t, c.r[3] + uint8_t(c.r[0])));"); return true; }

// Instructions without operands: their text. rax is c.r[0], rdx c.r[2].
bool emit_plain(Emit& e) {
    const char* text = nullptr;
    switch (e.in.info.mnemonic) {
    case ZYDIS_MNEMONIC_CBW: text = "x64_set16(c.r[0], uint16_t(int16_t(int8_t(c.r[0]))));"; break;
    case ZYDIS_MNEMONIC_CWDE: text = "c.r[0] = uint32_t(int32_t(int16_t(c.r[0])));"; break;
    case ZYDIS_MNEMONIC_CDQE: text = "c.r[0] = uint64_t(int64_t(int32_t(c.r[0])));"; break;
    case ZYDIS_MNEMONIC_CWD: text = "x64_set16(c.r[2], uint16_t(int16_t(c.r[0]) >> 15));"; break;
    case ZYDIS_MNEMONIC_CDQ: text = "c.r[2] = uint32_t(int32_t(c.r[0]) >> 31);"; break;
    case ZYDIS_MNEMONIC_CQO: text = "c.r[2] = uint64_t(int64_t(c.r[0]) >> 63);"; break;
    case ZYDIS_MNEMONIC_LAHF: text = "x64_set8h(c.r[0], uint8_t(x64_flags_word(c)));"; break;
    case ZYDIS_MNEMONIC_SAHF: text = "x64_set_low_flags(c, uint8_t(c.r[0] >> 8));"; break;
    case ZYDIS_MNEMONIC_CLC: text = "c.cf = 0;"; break;
    case ZYDIS_MNEMONIC_STC: text = "c.cf = 1;"; break;
    case ZYDIS_MNEMONIC_CMC: text = "c.cf ^= 1;"; break;
    case ZYDIS_MNEMONIC_CLD: text = "c.df = 0;"; break;
    case ZYDIS_MNEMONIC_STD: text = "c.df = 1;"; break;
    default: return false;
    }
    e.line("%s", text);
    return true;
}

}  // namespace

void register_integer(Registry& r) {
    r.add(ZYDIS_MNEMONIC_MOV, &emit_mov);
    r.add(ZYDIS_MNEMONIC_MOVNTI, &emit_mov);
    r.add(ZYDIS_MNEMONIC_MOVZX, &emit_mov);
    r.add(ZYDIS_MNEMONIC_MOVSX, &emit_movsx);
    r.add(ZYDIS_MNEMONIC_MOVSXD, &emit_movsx);
    r.add(ZYDIS_MNEMONIC_LEA, &emit_lea);
    r.add(ZYDIS_MNEMONIC_ADD, &emit_add);
    r.add(ZYDIS_MNEMONIC_ADC, &emit_adc);
    r.add(ZYDIS_MNEMONIC_SUB, &emit_sub);
    r.add(ZYDIS_MNEMONIC_SBB, &emit_sbb);
    r.add(ZYDIS_MNEMONIC_AND, &emit_and);
    r.add(ZYDIS_MNEMONIC_OR, &emit_or);
    r.add(ZYDIS_MNEMONIC_XOR, &emit_xor);
    r.add(ZYDIS_MNEMONIC_CMP, &emit_cmp);
    r.add(ZYDIS_MNEMONIC_TEST, &emit_test);
    r.add(ZYDIS_MNEMONIC_INC, &emit_inc);
    r.add(ZYDIS_MNEMONIC_DEC, &emit_dec);
    r.add(ZYDIS_MNEMONIC_NEG, &emit_neg);
    r.add(ZYDIS_MNEMONIC_NOT, &emit_not);
    r.add(ZYDIS_MNEMONIC_MUL, &emit_mul);
    r.add(ZYDIS_MNEMONIC_IMUL, &emit_imul);
    r.add(ZYDIS_MNEMONIC_DIV, &emit_div);
    r.add(ZYDIS_MNEMONIC_IDIV, &emit_idiv);
    r.add(ZYDIS_MNEMONIC_XCHG, &emit_xchg);
    r.add(ZYDIS_MNEMONIC_BSWAP, &emit_bswap);
    r.add(ZYDIS_MNEMONIC_MOVBE, &emit_movbe);
    r.add(ZYDIS_MNEMONIC_XLAT, &emit_xlatb);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CMOVO, ZYDIS_MNEMONIC_CMOVNO, ZYDIS_MNEMONIC_CMOVB, ZYDIS_MNEMONIC_CMOVNB, ZYDIS_MNEMONIC_CMOVZ, ZYDIS_MNEMONIC_CMOVNZ, ZYDIS_MNEMONIC_CMOVBE,
                                  ZYDIS_MNEMONIC_CMOVNBE, ZYDIS_MNEMONIC_CMOVS, ZYDIS_MNEMONIC_CMOVNS, ZYDIS_MNEMONIC_CMOVP, ZYDIS_MNEMONIC_CMOVNP, ZYDIS_MNEMONIC_CMOVL,
                                  ZYDIS_MNEMONIC_CMOVNL, ZYDIS_MNEMONIC_CMOVLE, ZYDIS_MNEMONIC_CMOVNLE})
        r.add(m, &emit_cmov);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_SETO, ZYDIS_MNEMONIC_SETNO, ZYDIS_MNEMONIC_SETB, ZYDIS_MNEMONIC_SETNB, ZYDIS_MNEMONIC_SETZ, ZYDIS_MNEMONIC_SETNZ, ZYDIS_MNEMONIC_SETBE,
                                  ZYDIS_MNEMONIC_SETNBE, ZYDIS_MNEMONIC_SETS, ZYDIS_MNEMONIC_SETNS, ZYDIS_MNEMONIC_SETP, ZYDIS_MNEMONIC_SETNP, ZYDIS_MNEMONIC_SETL,
                                  ZYDIS_MNEMONIC_SETNL, ZYDIS_MNEMONIC_SETLE, ZYDIS_MNEMONIC_SETNLE})
        r.add(m, &emit_setcc);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CBW, ZYDIS_MNEMONIC_CWDE, ZYDIS_MNEMONIC_CDQE, ZYDIS_MNEMONIC_CWD, ZYDIS_MNEMONIC_CDQ, ZYDIS_MNEMONIC_CQO, ZYDIS_MNEMONIC_LAHF,
                                  ZYDIS_MNEMONIC_SAHF, ZYDIS_MNEMONIC_CLC, ZYDIS_MNEMONIC_STC, ZYDIS_MNEMONIC_CMC, ZYDIS_MNEMONIC_CLD, ZYDIS_MNEMONIC_STD})
        r.add(m, &emit_plain);
}

}  // namespace nue::x64recomp
