#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
// The condition of jcc, setcc and cmovcc is in the low bits of the opcode; jecxz and loop are not here.
bool has_condition(const Insn& i) {
    const uint8_t op = i.d.opcode;
    return i.d.opcode_map == ZYDIS_OPCODE_MAP_0F ? (op & 0xF0) == 0x80 || (op & 0xF0) == 0x90 || (op & 0xF0) == 0x40 : i.d.opcode_map == ZYDIS_OPCODE_MAP_DEFAULT && (op & 0xF0) == 0x70;
}
}  // namespace

bool emit_control(Emitter& e) {
    const Insn& i = e.i;
    switch (i.d.meta.category) {
    case ZYDIS_CATEGORY_CALL:
        if (i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR) return false;
        if (is_immediate(i.op[0])) {
            e.line("X86_PUSH32(0x{:X}u);", i.end());
            if (i.relative() == i.end()) return true;                                     // call $+5
            e.save_flags();
            e.call_address(i.relative());
        } else {
            e.line("const uint32_t t = {};", e.value(i.op[0]));                           // before the push: call [esp + n]
            e.line("X86_PUSH32(0x{:X}u);", i.end());
            e.save_flags();
            e.line("X86_CALL_ADDRESS(t);");
        }
        e.load_flags();
        return true;
    case ZYDIS_CATEGORY_UNCOND_BR: {
        if (i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR) return false;
        if (is_immediate(i.op[0])) { e.line("{}", e.go(i.relative())); return true; }
        e.line("const uint32_t t = {};", e.value(i.op[0]));
        if (const auto table = e.unit.jump_tables.find(i.address); table != e.unit.jump_tables.end()) {
            // Over the address, not the index: a table that was read too short still goes where the program says.
            e.line("switch (t) {{");
            for (const uint32_t target : table->second.targets) e.line("case 0x{:X}u: {}", target, e.go(target));
            e.line("}}");
        }
        e.save_flags();
        e.line("X86_CALL_ADDRESS(t);");
        e.line("return;");
        return true;
    }
    case ZYDIS_CATEGORY_COND_BR:
        if (!has_condition(i)) return false;                                              // jecxz, loop: package x86-integer
        e.line("if ({}) {{ {} }}", Emitter::condition(i.d.opcode), e.go(i.relative()));
        return true;
    case ZYDIS_CATEGORY_RET:
        if (i.mnemonic() != ZYDIS_MNEMONIC_RET || i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR) return false;
        e.save_flags();
        e.line("ctx.esp.u32 += {}u;", 4 + (i.operands() ? unsigned(i.op[0].imm.value.u) : 0));
        e.line("return;");
        return true;
    case ZYDIS_CATEGORY_SETCC:
        e.assign(i.op[0], fmt::format("uint8_t({})", Emitter::condition(i.d.opcode)));
        return true;
    case ZYDIS_CATEGORY_CMOV:                                                              // the source is read in any case
        e.line("const {} v = {};", Emitter::type(i.op[0].size), e.value(i.op[1]));
        e.line("if ({}) {} = v;", Emitter::condition(i.d.opcode), e.value(i.op[0]));
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
