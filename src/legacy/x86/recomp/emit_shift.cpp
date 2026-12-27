#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
const char* helper(ZydisMnemonic m) {
    switch (m) {
    case ZYDIS_MNEMONIC_SHL: return "x86_shl";
    case ZYDIS_MNEMONIC_SHR: return "x86_shr";
    case ZYDIS_MNEMONIC_SAR: return "x86_sar";
    case ZYDIS_MNEMONIC_ROL: return "x86_rol";
    case ZYDIS_MNEMONIC_ROR: return "x86_ror";
    case ZYDIS_MNEMONIC_RCL: return "x86_rcl";
    case ZYDIS_MNEMONIC_RCR: return "x86_rcr";
    case ZYDIS_MNEMONIC_SHLD: return "x86_shld";
    case ZYDIS_MNEMONIC_SHRD: return "x86_shrd";
    default: return nullptr;
    }
}
}  // namespace

bool emit_shift(Emitter& e) {
    const Insn& i = e.i;
    const char* const name = helper(i.mnemonic());
    if (!name) return false;
    const bool two = i.operands() == 3;                                    // shld, shrd: the bits that come in are of the second operand
    const ZydisDecodedOperand& by = i.op[two ? 2 : 1];
    const uint32_t count = is_immediate(by) ? uint32_t(by.imm.value.u) & 31 : 0;
    if (is_immediate(by) && !count && is_register(i.op[0])) return true;   // by 0: nothing, not even flags
    const std::string amount = is_immediate(by) ? fmt::format("{}u", count) : e.value(by);
    e.modify(i.op[0], [&](const std::string& old) { return two ? e.call(name, i.op[0].size, {old, e.value(i.op[1]), amount}) : e.call(name, i.op[0].size, {old, amount}); });
    return true;
}

}  // namespace nue::legacy::x86::tool
