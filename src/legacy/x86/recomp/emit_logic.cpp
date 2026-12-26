#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_logic(Emitter& e) {
    const Insn& i = e.i;
    const unsigned bits = i.op[0].size;
    const auto two = [&](char op) {
        e.modify(i.op[0], [&](const std::string& old) { return e.call("x86_logic", bits, {fmt::format("{}({} {} {})", Emitter::type(bits), old, op, e.value(i.op[1]))}); });
        return true;
    };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_AND: return two('&');
    case ZYDIS_MNEMONIC_OR: return two('|');
    case ZYDIS_MNEMONIC_XOR: return two('^');
    case ZYDIS_MNEMONIC_TEST: e.line("{};", e.call("x86_logic", bits, {fmt::format("{}({} & {})", Emitter::type(bits), e.value(i.op[0]), e.value(i.op[1]))})); return true;
    case ZYDIS_MNEMONIC_NOT: e.modify(i.op[0], [&](const std::string& old) { return fmt::format("{}(~{})", Emitter::type(bits), old); }); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
