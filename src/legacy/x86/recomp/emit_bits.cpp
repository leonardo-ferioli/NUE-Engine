#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
// A register as index reaches beyond the operand in memory; an immediate, and any index on a register, counts modulo the operand's size.
bool emit_test(Emitter& e, const char* helper, bool writes) {
    const Insn& i = e.i;
    const unsigned bits = i.op[0].size;
    const char* const type = Emitter::type(bits);
    const std::string index = is_immediate(i.op[1]) ? fmt::format("{}u", uint32_t(i.op[1].imm.value.u) & (bits - 1)) : e.value(i.op[1]);
    if (is_register(i.op[0])) {
        const std::string r = e.value(i.op[0]), v = e.call(helper, bits, {r, index});
        if (writes) e.line("{} = {};", r, v);
        else e.line("{};", v);
        return true;
    }
    e.line("const uint32_t a = {};", is_immediate(i.op[1]) ? e.address(i.op[0]) : fmt::format("x86_bit_address<{}>({}, {})", type, e.address(i.op[0]), index));
    const std::string v = e.call(helper, bits, {e.load(type, i.op[0], "a"), index});
    if (writes) e.store(type, i.op[0], "a", v);
    else e.line("{};", v);
    return true;
}
}  // namespace

bool emit_bits(Emitter& e) {
    const Insn& i = e.i;
    const auto scan = [&](const char* helper) {
        const std::string to = e.value(i.op[0]);
        e.line("{} = {};", to, e.call(helper, i.op[0].size, {to, e.value(i.op[1])}));
        return true;
    };
    const auto digits = [&](const char* helper) { e.line("{}<0x{:X}u>(f, ctx);", helper, e.needed()); return true; };
    const uint32_t by = uint32_t(i.d.raw.imm[0].value.u) & 0xFF;                           // of aam and aad
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_BT: return emit_test(e, "x86_bt", false);
    case ZYDIS_MNEMONIC_BTS: return emit_test(e, "x86_bts", true);
    case ZYDIS_MNEMONIC_BTR: return emit_test(e, "x86_btr", true);
    case ZYDIS_MNEMONIC_BTC: return emit_test(e, "x86_btc", true);
    case ZYDIS_MNEMONIC_BSF: case ZYDIS_MNEMONIC_TZCNT: return scan("x86_bsf");            // a prefix F3 made new instructions of these two; this processor ignores it
    case ZYDIS_MNEMONIC_BSR: case ZYDIS_MNEMONIC_LZCNT: return scan("x86_bsr");
    case ZYDIS_MNEMONIC_DAA: return digits("x86_daa");
    case ZYDIS_MNEMONIC_DAS: return digits("x86_das");
    case ZYDIS_MNEMONIC_AAA: return digits("x86_aaa");
    case ZYDIS_MNEMONIC_AAS: return digits("x86_aas");
    case ZYDIS_MNEMONIC_AAD: e.line("x86_aad<0x{:X}u>(f, ctx, {});", e.needed(), by); return true;
    case ZYDIS_MNEMONIC_AAM:
        if (by) { e.line("x86_aam<0x{:X}u>(f, ctx, {});", e.needed(), by); return true; }
        e.save_flags();
        e.line("X86_RAISE(0x{:X}u, kStatusIntegerDivideByZero);", i.address);
        e.load_flags();
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
