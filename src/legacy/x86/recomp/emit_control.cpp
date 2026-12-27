#include "recomp/emitter.hpp"

#include <algorithm>
#include <set>

namespace nue::legacy::x86::tool {
namespace {
// The condition of jcc, setcc and cmovcc is in the low bits of the opcode; jecxz and loop are not here.
bool has_condition(const Insn& i) {
    const uint8_t op = i.d.opcode;
    return i.d.opcode_map == ZYDIS_OPCODE_MAP_0F ? (op & 0xF0) == 0x80 || (op & 0xF0) == 0x90 || (op & 0xF0) == 0x40 : i.d.opcode_map == ZYDIS_OPCODE_MAP_DEFAULT && (op & 0xF0) == 0x70;
}

// The instruction that always runs before this one; not valid when something else may come here.
Insn before(const Emitter& e) {
    const auto at = std::lower_bound(e.fn.code.begin(), e.fn.code.end(), e.i.address);
    if (at == e.fn.code.begin() || at == e.fn.code.end() || *at != e.i.address || e.fn.labels.contains(e.i.address)) return {};
    Insn i = e.unit.decoder->at(*(at - 1));
    if (i.valid && i.end() != e.i.address) i.valid = false;
    return i;
}

// A return address is the guest's own, so `ret` pops it and returns to the host's caller, which goes on behind the call. Only when the function pushed the address
// itself, in the instruction before, is it something else: a constant is a jump written in two instructions; a register may hold a target or the return address that
// the function moved, and the run time looks.
bool emit_return(Emitter& e) {
    const Insn& i = e.i;
    if (i.mnemonic() != ZYDIS_MNEMONIC_RET || i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR || i.d.operand_width == 16) return false;
    const unsigned bytes = 4 + (i.operands() ? unsigned(i.op[0].imm.value.u) : 0);
    const Insn push = before(e);
    const bool pushed = push.valid && push.mnemonic() == ZYDIS_MNEMONIC_PUSH && push.d.operand_width != 16;
    if (pushed && is_immediate(push.op[0])) {
        e.line("ctx.esp.u32 += {}u;", bytes);
        e.line("{}", e.go(uint32_t(push.op[0].imm.value.u)));
        return true;
    }
    e.save_flags();
    if (pushed) e.line("const uint32_t t = X86_RAM_LOAD(uint32_t, ctx.esp.u32);");
    e.line("ctx.esp.u32 += {}u;", bytes);
    if (pushed) e.line("X86_RETURN_TO(t);");
    e.line("return;");
    return true;
}

// loop, loope, loopne, jecxz: they count in ecx (cx with the prefix 67) and leave the flags alone.
bool emit_count(Emitter& e) {
    const Insn& i = e.i;
    const char* const count = i.d.address_width == 16 ? "ctx.ecx.u16" : "ctx.ecx.u32";
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_JCXZ: case ZYDIS_MNEMONIC_JECXZ: e.line("if (!{}) {{ {} }}", count, e.go(i.relative())); return true;
    case ZYDIS_MNEMONIC_LOOP: e.line("if (--{}) {{ {} }}", count, e.go(i.relative())); return true;
    case ZYDIS_MNEMONIC_LOOPE: e.line("if (--{} && f.zf) {{ {} }}", count, e.go(i.relative())); return true;
    case ZYDIS_MNEMONIC_LOOPNE: e.line("if (--{} && !f.zf) {{ {} }}", count, e.go(i.relative())); return true;
    default: return false;
    }
}
}  // namespace

bool emit_control(Emitter& e) {
    const Insn& i = e.i;
    switch (i.d.meta.category) {
    case ZYDIS_CATEGORY_CALL:
        if (i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR || i.d.operand_width == 16) return false;      // with the prefix 66 the target loses its upper half: not code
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
        if (i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR || i.d.operand_width == 16) return false;
        if (is_immediate(i.op[0])) { e.line("{}", e.go(i.relative())); return true; }
        e.line("const uint32_t t = {};", e.value(i.op[0]));
        if (const auto table = e.unit.jump_tables.find(i.address); table != e.unit.jump_tables.end()) {
            // Over the address, not the index: a table that was read too short still goes where the program says.
            e.line("switch (t) {{");
            for (const uint32_t target : std::set<uint32_t>(table->second.targets.begin(), table->second.targets.end())) e.line("case 0x{:X}u: {}", target, e.go(target));
            e.line("}}");
        }
        e.save_flags();
        e.line("X86_CALL_ADDRESS(t);");
        e.line("return;");
        return true;
    }
    case ZYDIS_CATEGORY_COND_BR:
        if (i.d.operand_width == 16) return false;
        if (!has_condition(i)) return emit_count(e);
        e.line("if ({}) {{ {} }}", Emitter::condition(i.d.opcode), e.go(i.relative()));
        return true;
    case ZYDIS_CATEGORY_RET: return emit_return(e);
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
