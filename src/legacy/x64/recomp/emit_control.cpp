// nue_x64_recomp, family "control": jmp jcc call ret loop loope loopne jrcxz push pop leave enter pushfq popfq.
// The analysis has already said what each jump and call is (Step::flow); this writes it through the functions of Emit for it. Helpers: x64_memory.h, x64_flags.h.
#include "families.h"

#include <set>

namespace nue::x64recomp {
namespace {

bool emit_jmp(Emit& e) {
    switch (e.step.flow) {
    case Flow::Jump: case Flow::TailCall: e.jump(e.step.target); return true;
    case Flow::TailIndirect: e.tail_address(e.read(0)); return true;
    case Flow::Switch: {
        // Not the index: the address the code itself computed. A table of the wrong size can add labels, never a wrong target.
        const JumpTable* table = nullptr;
        for (const JumpTable& t : e.function.tables) if (t.jump == e.in.rva) table = &t;
        if (!table) return false;
        const std::set<uint64_t> targets(table->targets.begin(), table->targets.end());
        e.line("switch (%s - %s_image) {", e.read(0).c_str(), e.program.image.name.c_str());
        for (const uint64_t rva : targets) { e.line("case 0x%llx:", static_cast<unsigned long long>(rva)); e.jump(rva); }
        e.line("default: break;");
        e.line("}");
        e.tail_address(e.read(0));
        return true;
    }
    default: return false;
    }
}

bool emit_jcc(Emit& e) {
    const char* condition = condition_of(e.in.info.mnemonic);
    if (!condition) return false;
    e.jump_if(condition, e.step.target);
    return true;
}

bool emit_jrcxz(Emit& e) {
    e.jump_if(e.in.is(ZYDIS_MNEMONIC_JECXZ) ? "uint32_t(c.r[1]) == 0" : "c.r[1] == 0", e.step.target);
    return true;
}

bool emit_loop(Emit& e) {                              // rcx counts, no flag changes; with the 67 prefix ecx does
    const char* more = e.in.is(ZYDIS_MNEMONIC_LOOPE) ? " && c.zf" : e.in.is(ZYDIS_MNEMONIC_LOOPNE) ? " && !c.zf" : "";
    e.line(e.in.info.address_width == 32 ? "c.r[1] = uint32_t(c.r[1] - 1);" : "c.r[1] -= 1;");
    e.jump_if(e.format("c.r[1] != 0%s", more), e.step.target);
    return true;
}

bool emit_call(Emit& e) {
    if (e.step.flow == Flow::CallIndirect) e.call_address(e.read(0));
    else e.call(e.step.target);
    if (!e.step.returns) e.trap("a function that never returns has returned");
    return true;
}

bool emit_ret(Emit& e) {
    e.ret(e.count() ? unsigned(e.operand(0).imm.value.u & 0xFFFF) : 0);
    return true;
}

bool general_operand(const Emit& e) {                  // not push fs
    return !e.is_register(0) || ZydisRegisterGetClass(e.operand(0).reg.value) != ZYDIS_REGCLASS_SEGMENT;
}

bool emit_push(Emit& e) {
    if (!general_operand(e)) return false;
    const unsigned bits = e.in.info.operand_width == 16 ? 16 : 64;
    e.line("{ const %s v = %s; x64_push%u(c, v); }", Emit::type(bits), e.read(0, bits).c_str(), bits);       // read first: push rsp stores the old value
    return true;
}

bool emit_pop(Emit& e) {
    if (!general_operand(e)) return false;
    const unsigned bits = e.in.info.operand_width == 16 ? 16 : 64;
    e.line("{ const %s v = x64_pop%u(c);", Emit::type(bits), bits);
    e.write(0, "v");                                   // an address through rsp is worked out after the pop, as the processor does
    e.line("}");
    return true;
}

bool emit_leave(Emit& e) { e.line("c.r[4] = c.r[5]; c.r[5] = x64_pop64(c);"); return true; }

bool emit_enter(Emit& e) {
    if (e.operand(1).imm.value.u & 31) return false;   // nested frames: no compiler of the two consoles makes them
    e.line("x64_push64(c, c.r[5]); c.r[5] = c.r[4]; c.r[4] -= %u;", unsigned(e.operand(0).imm.value.u & 0xFFFF));
    return true;
}

bool emit_pushf(Emit& e) { e.line(e.in.info.operand_width == 16 ? "x64_push16(c, uint16_t(x64_flags_word(c)));" : "x64_push64(c, x64_flags_word(c));"); return true; }
bool emit_popf(Emit& e) { e.line(e.in.info.operand_width == 16 ? "x64_set_flags_word(c, x64_pop16(c));" : "x64_set_flags_word(c, x64_pop64(c));"); return true; }

}  // namespace

void register_control(Registry& r) {
    r.add(ZYDIS_MNEMONIC_JMP, &emit_jmp);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_JO, ZYDIS_MNEMONIC_JNO, ZYDIS_MNEMONIC_JB, ZYDIS_MNEMONIC_JNB, ZYDIS_MNEMONIC_JZ, ZYDIS_MNEMONIC_JNZ, ZYDIS_MNEMONIC_JBE, ZYDIS_MNEMONIC_JNBE,
                                  ZYDIS_MNEMONIC_JS, ZYDIS_MNEMONIC_JNS, ZYDIS_MNEMONIC_JP, ZYDIS_MNEMONIC_JNP, ZYDIS_MNEMONIC_JL, ZYDIS_MNEMONIC_JNL, ZYDIS_MNEMONIC_JLE, ZYDIS_MNEMONIC_JNLE})
        r.add(m, &emit_jcc);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_JRCXZ, ZYDIS_MNEMONIC_JECXZ}) r.add(m, &emit_jrcxz);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_LOOP, ZYDIS_MNEMONIC_LOOPE, ZYDIS_MNEMONIC_LOOPNE}) r.add(m, &emit_loop);
    r.add(ZYDIS_MNEMONIC_CALL, &emit_call);
    r.add(ZYDIS_MNEMONIC_RET, &emit_ret);
    r.add(ZYDIS_MNEMONIC_PUSH, &emit_push);
    r.add(ZYDIS_MNEMONIC_POP, &emit_pop);
    r.add(ZYDIS_MNEMONIC_LEAVE, &emit_leave);
    r.add(ZYDIS_MNEMONIC_ENTER, &emit_enter);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PUSHF, ZYDIS_MNEMONIC_PUSHFQ}) r.add(m, &emit_pushf);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_POPF, ZYDIS_MNEMONIC_POPFQ}) r.add(m, &emit_popf);
}

}  // namespace nue::x64recomp
