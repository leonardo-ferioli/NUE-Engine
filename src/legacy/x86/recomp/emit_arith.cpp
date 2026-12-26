#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_arith(Emitter& e) {
    const Insn& i = e.i;
    const auto two = [&](const char* helper) {
        e.modify(i.op[0], [&](const std::string& old) { return e.call(helper, i.op[0].size, {old, e.value(i.op[1])}); });
        return true;
    };
    const auto one = [&](const char* helper) {
        e.modify(i.op[0], [&](const std::string& old) { return e.call(helper, i.op[0].size, {old}); });
        return true;
    };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_ADD: return two("x86_add");
    case ZYDIS_MNEMONIC_ADC: return two("x86_adc");
    case ZYDIS_MNEMONIC_SUB: return two("x86_sub");
    case ZYDIS_MNEMONIC_SBB: return two("x86_sbb");
    case ZYDIS_MNEMONIC_CMP: e.line("{};", e.call("x86_sub", i.op[0].size, {e.value(i.op[0]), e.value(i.op[1])})); return true;
    case ZYDIS_MNEMONIC_INC: return one("x86_inc");
    case ZYDIS_MNEMONIC_DEC: return one("x86_dec");
    case ZYDIS_MNEMONIC_NEG: return one("x86_neg");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
