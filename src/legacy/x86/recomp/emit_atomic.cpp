#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
// Without a prefix: the guest's threads take turns, so the plain forms need nothing. xchg with memory is locked in any case.
bool emit_exchange(Emitter& e, bool locked) {
    const Insn& i = e.i;
    const unsigned bits = i.op[0].size;
    const char* const type = Emitter::type(bits);
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_XCHG: {
        if (!is_memory(i.op[0]) && !is_memory(i.op[1])) return false;                       // emit_move
        const ZydisDecodedOperand &memory = i.op[is_memory(i.op[0]) ? 0 : 1], &other = i.op[is_memory(i.op[0]) ? 1 : 0];
        const std::string r = e.value(other);
        e.line("{} = x86_lock_xchg<{}>(ctx, base, {}, {});", r, type, e.address(memory), r);
        return true;
    }
    case ZYDIS_MNEMONIC_XADD: {
        const std::string r = e.value(i.op[1]);
        if (locked) { e.line("{} = {};", r, e.call("x86_lock_xadd", bits, {"ctx", "base", e.address(i.op[0]), r})); return true; }
        if (is_memory(i.op[0])) e.line("const uint32_t a = {};", e.address(i.op[0]));
        e.line("const {} old = {};", type, is_memory(i.op[0]) ? e.load(type, i.op[0], "a") : e.value(i.op[0]));
        e.line("const {} sum = {};", type, e.call("x86_add", bits, {"old", r}));
        e.line("{} = old;", r);                                                             // first the source: xadd eax, eax ends with the sum
        if (is_memory(i.op[0])) e.store(type, i.op[0], "a", "sum");
        else e.assign(i.op[0], "sum");
        return true;
    }
    case ZYDIS_MNEMONIC_CMPXCHG:
        if (locked) e.line("{};", e.call("x86_lock_cmpxchg", bits, {"ctx", "base", e.address(i.op[0]), e.value(i.op[1])}));
        else e.modify(i.op[0], [&](const std::string& old) { return e.call("x86_cmpxchg", bits, {"ctx", old, e.value(i.op[1])}); });
        return true;
    case ZYDIS_MNEMONIC_CMPXCHG8B:
        e.line("x86_cmpxchg8b<0x{:X}u, {}>(f, ctx, base, {});", e.needed(), locked, e.address(i.op[0]));
        return true;
    default: return false;
    }
}
}  // namespace

bool emit_atomic(Emitter& e) {
    const Insn& i = e.i;
    const bool locked = i.has(ZYDIS_ATTRIB_HAS_LOCK);
    if (emit_exchange(e, locked)) return true;
    if (!locked) return false;
    const unsigned bits = i.op[0].size;
    const auto two = [&](const char* helper) { e.line("{};", e.call(helper, bits, {"ctx", "base", e.address(i.op[0]), e.value(i.op[1])})); return true; };
    const auto one = [&](const char* helper) { e.line("{};", e.call(helper, bits, {"ctx", "base", e.address(i.op[0])})); return true; };
    const auto bit = [&](const char* helper) {
        const bool constant = is_immediate(i.op[1]);
        const std::string index = constant ? fmt::format("{}u", uint32_t(i.op[1].imm.value.u) & (bits - 1)) : e.value(i.op[1]);
        const std::string address = constant ? e.address(i.op[0]) : fmt::format("x86_bit_address<{}>({}, {})", Emitter::type(bits), e.address(i.op[0]), index);
        e.line("{};", e.call(helper, bits, {"ctx", "base", address, index}));
        return true;
    };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_ADD: return two("x86_lock_add");
    case ZYDIS_MNEMONIC_ADC: return two("x86_lock_adc");
    case ZYDIS_MNEMONIC_SUB: return two("x86_lock_sub");
    case ZYDIS_MNEMONIC_SBB: return two("x86_lock_sbb");
    case ZYDIS_MNEMONIC_AND: return two("x86_lock_and");
    case ZYDIS_MNEMONIC_OR: return two("x86_lock_or");
    case ZYDIS_MNEMONIC_XOR: return two("x86_lock_xor");
    case ZYDIS_MNEMONIC_INC: return one("x86_lock_inc");
    case ZYDIS_MNEMONIC_DEC: return one("x86_lock_dec");
    case ZYDIS_MNEMONIC_NEG: return one("x86_lock_neg");
    case ZYDIS_MNEMONIC_NOT: e.line("x86_lock_not<{}>(ctx, base, {});", Emitter::type(bits), e.address(i.op[0])); return true;
    case ZYDIS_MNEMONIC_BTS: return bit("x86_lock_bts");
    case ZYDIS_MNEMONIC_BTR: return bit("x86_lock_btr");
    case ZYDIS_MNEMONIC_BTC: return bit("x86_lock_btc");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
