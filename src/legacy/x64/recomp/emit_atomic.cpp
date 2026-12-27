// nue_x64_recomp, family "atomic": every instruction with the lock prefix, xchg with memory (locked by itself), and cmpxchg, xadd, cmpxchg8b and cmpxchg16b with and
// without the prefix. The code it writes calls the helpers of include/nue_legacy/x64/x64_atomic.h. Table and differences: notes/memory_ops.md.
//
// The other families answer false for a locked form (Emit::locked), and the ones here answer false for the rest.
#include "families.h"

namespace nue::x64recomp {
namespace {

// lock op [m], r or immediate
bool two_operands(Emit& e, const char* helper) {
    if (!e.locked()) return false;
    e.line("%s<%s>(c, %s, %s, 0x%x);", helper, Emit::type(e.bits(0)), e.address(0).c_str(), e.read(1, e.bits(0)).c_str(), e.live());
    return true;
}
bool emit_add(Emit& e) { return two_operands(e, "x64_lock_add"); }
bool emit_adc(Emit& e) { return two_operands(e, "x64_lock_adc"); }
bool emit_sub(Emit& e) { return two_operands(e, "x64_lock_sub"); }
bool emit_sbb(Emit& e) { return two_operands(e, "x64_lock_sbb"); }
bool emit_and(Emit& e) { return two_operands(e, "x64_lock_and"); }
bool emit_or(Emit& e) { return two_operands(e, "x64_lock_or"); }
bool emit_xor(Emit& e) { return two_operands(e, "x64_lock_xor"); }

// lock op [m]
bool one_operand(Emit& e, const char* helper) {
    if (!e.locked()) return false;
    e.line("%s<%s>(c, %s, 0x%x);", helper, Emit::type(e.bits(0)), e.address(0).c_str(), e.live());
    return true;
}
bool emit_inc(Emit& e) { return one_operand(e, "x64_lock_inc"); }
bool emit_dec(Emit& e) { return one_operand(e, "x64_lock_dec"); }
bool emit_neg(Emit& e) { return one_operand(e, "x64_lock_neg"); }
bool emit_not(Emit& e) { return one_operand(e, "x64_lock_not"); }

// lock bts [m], r or immediate: a register reaches bits outside the operand, an immediate does not
bool bit_operand(Emit& e, const char* helper) {
    if (!e.locked()) return false;
    const char* t = Emit::type(e.bits(0));
    const std::string offset = e.read(1, e.bits(0));
    const std::string address = e.is_immediate(1) ? e.address(0) : e.format("x64_lock_bit_address<%s>(%s, %s)", t, e.address(0).c_str(), offset.c_str());
    e.line("%s<%s>(c, %s, %s, 0x%x);", helper, t, address.c_str(), offset.c_str(), e.live());
    return true;
}
bool emit_bts(Emit& e) { return bit_operand(e, "x64_lock_bts"); }
bool emit_btr(Emit& e) { return bit_operand(e, "x64_lock_btr"); }
bool emit_btc(Emit& e) { return bit_operand(e, "x64_lock_btc"); }

bool emit_xchg(Emit& e) {
    if (!e.locked()) return false;                     // between registers: the integer family's
    const unsigned memory = e.is_memory(0) ? 0 : 1, other = 1 - memory;
    e.write(other, e.format("x64_lock_xchg<%s>(c, %s, %s)", Emit::type(e.bits(memory)), e.address(memory).c_str(), e.read(other).c_str()));
    return true;
}

bool emit_xadd(Emit& e) {
    const char* t = Emit::type(e.bits(0));
    if (e.locked()) {
        e.write(1, e.format("x64_lock_xadd<%s>(c, %s, %s, 0x%x)", t, e.address(0).c_str(), e.read(1).c_str(), e.live()));
        return true;
    }
    e.line("{ const %s a = %s, b = %s, sum = x64_add<%s>(c, a, b, 0x%x);", t, e.read(0).c_str(), e.read(1).c_str(), t, e.live());
    if (e.is_memory(0)) { e.write(0, "sum"); e.write(1, "a"); }       // the address may be made of the register
    else { e.write(1, "a"); e.write(0, "sum"); }                      // the same register twice keeps the sum
    e.line("}");
    return true;
}

bool emit_cmpxchg(Emit& e) {
    const char* t = Emit::type(e.bits(0));
    if (e.locked()) {
        e.line("x64_lock_cmpxchg<%s>(c, %s, %s, 0x%x);", t, e.address(0).c_str(), e.read(1).c_str(), e.live());
        return true;
    }
    e.line("{ const %s a = %s, b = %s;", t, e.read(0).c_str(), e.read(1).c_str());
    e.line("if (x64_cmpxchg_equal<%s>(c, a, 0x%x)) {", t, e.live());
    e.write(0, "b");
    e.line("} else x64_set_accumulator<%s>(c, a);", t);               // a destination that is a register keeps all of its 64 bits
    e.line("}");
    return true;
}

bool emit_cmpxchg8b(Emit& e) {
    e.line("%s(c, %s, 0x%x);", e.locked() ? "x64_lock_cmpxchg8b" : "x64_cmpxchg8b", e.address(0).c_str(), e.live());
    return true;
}
bool emit_cmpxchg16b(Emit& e) {
    e.line("%s(c, %s, %s, 0x%x);", e.locked() ? "x64_lock_cmpxchg16b" : "x64_cmpxchg16b", e.address(0).c_str(), e.image(e.in.rva).c_str(), e.live());
    return true;
}

}  // namespace

void register_atomic(Registry& r) {
    r.add(ZYDIS_MNEMONIC_ADD, &emit_add);
    r.add(ZYDIS_MNEMONIC_ADC, &emit_adc);
    r.add(ZYDIS_MNEMONIC_SUB, &emit_sub);
    r.add(ZYDIS_MNEMONIC_SBB, &emit_sbb);
    r.add(ZYDIS_MNEMONIC_AND, &emit_and);
    r.add(ZYDIS_MNEMONIC_OR, &emit_or);
    r.add(ZYDIS_MNEMONIC_XOR, &emit_xor);
    r.add(ZYDIS_MNEMONIC_INC, &emit_inc);
    r.add(ZYDIS_MNEMONIC_DEC, &emit_dec);
    r.add(ZYDIS_MNEMONIC_NEG, &emit_neg);
    r.add(ZYDIS_MNEMONIC_NOT, &emit_not);
    r.add(ZYDIS_MNEMONIC_BTS, &emit_bts);
    r.add(ZYDIS_MNEMONIC_BTR, &emit_btr);
    r.add(ZYDIS_MNEMONIC_BTC, &emit_btc);
    r.add(ZYDIS_MNEMONIC_XCHG, &emit_xchg);
    r.add(ZYDIS_MNEMONIC_XADD, &emit_xadd);
    r.add(ZYDIS_MNEMONIC_CMPXCHG, &emit_cmpxchg);
    r.add(ZYDIS_MNEMONIC_CMPXCHG8B, &emit_cmpxchg8b);
    r.add(ZYDIS_MNEMONIC_CMPXCHG16B, &emit_cmpxchg16b);
}

}  // namespace nue::x64recomp
