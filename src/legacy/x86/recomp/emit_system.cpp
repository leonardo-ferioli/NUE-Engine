#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
// What this processor has. An instruction of any other set means that the bytes are data, or a path that asks cpuid first: it stays untranslated on purpose, and the
// message says why.
bool on_a_pentium_3(ZydisISASet set) {
    switch (set) {
    case ZYDIS_ISA_SET_I86: case ZYDIS_ISA_SET_I186: case ZYDIS_ISA_SET_I286REAL: case ZYDIS_ISA_SET_I286PROTECTED: case ZYDIS_ISA_SET_I386: case ZYDIS_ISA_SET_I486:
    case ZYDIS_ISA_SET_I486REAL: case ZYDIS_ISA_SET_PENTIUMREAL: case ZYDIS_ISA_SET_PENTIUMMMX: case ZYDIS_ISA_SET_PPRO: case ZYDIS_ISA_SET_FAT_NOP: case ZYDIS_ISA_SET_LAHF:
    case ZYDIS_ISA_SET_PAUSE: case ZYDIS_ISA_SET_RDPMC: case ZYDIS_ISA_SET_CMOV: case ZYDIS_ISA_SET_FCMOV: case ZYDIS_ISA_SET_FCOMI: case ZYDIS_ISA_SET_X87:
    case ZYDIS_ISA_SET_FXSAVE: case ZYDIS_ISA_SET_SSE: case ZYDIS_ISA_SET_SSEMXCSR: case ZYDIS_ISA_SET_SSE_PREFETCH:
        return true;
    default: return false;
    }
}

bool emit_ports(Emitter& e) {
    const Insn& i = e.i;
    const bool in = i.mnemonic() == ZYDIS_MNEMONIC_IN;
    const ZydisDecodedOperand &port = i.op[in ? 1 : 0], &value = i.op[in ? 0 : 1];
    const std::string at = is_immediate(port) ? fmt::format("0x{:X}u", uint32_t(port.imm.value.u) & 0xFF) : "ctx.edx.u16";
    if (in) e.assign(value, fmt::format("{}(X86_PORT_IN({}, {}u))", Emitter::type(value.size), at, value.size / 8));
    else e.line("X86_PORT_OUT({}, {}u, {});", at, value.size / 8, e.reg(value.reg.value));
    return true;
}

// Behind an int3 the analysis reads no further: usually it fills the space between functions. The machine may answer it all the same; then the code goes on where
// something else already leads.
bool emit_breakpoint(Emitter& e) {
    const Insn& i = e.i;
    e.save_flags();
    e.line("X86_INTERRUPT(0x{:X}u, 3u);", i.address);
    e.load_flags();
    if (e.inside(i.end())) e.line("{}", e.go(i.end()));
    else e.line("X86_TRAP(0x{:X}u, \"the code behind an int3 was not translated\");", i.address);
    return true;
}
}  // namespace

bool emit_system(Emitter& e) {
    const Insn& i = e.i;
    const auto text = [&] { return e.unit.decoder->text(i); };
    // The machine hears of it, and nothing else happens. What it reads is 0 before the call: a machine that knows better puts its answer in the registers.
    const auto privileged = [&] { e.line("X86_PRIVILEGED(0x{:X}u, \"{}\");", i.address, text()); return true; };
    const auto trap = [&] { e.line("X86_TRAP(0x{:X}u, \"{}\");", i.address, text()); return true; };
    const auto interrupt = [&](const char* condition, unsigned vector) {
        e.line("{}{{ x86_save_flags(ctx, f); X86_INTERRUPT(0x{:X}u, {}u); x86_load_flags(ctx, f); }}", condition, i.address, vector);
        return true;
    };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_CPUID: e.line("ctx.machine->cpuid(ctx);"); return true;
    case ZYDIS_MNEMONIC_RDTSC: e.line("x86_rdtsc(ctx);"); return true;
    case ZYDIS_MNEMONIC_IN: case ZYDIS_MNEMONIC_OUT: return emit_ports(e);

    case ZYDIS_MNEMONIC_INT: return interrupt("", unsigned(i.d.raw.imm[0].value.u & 0xFF));
    case ZYDIS_MNEMONIC_INT1: return interrupt("", 1);
    case ZYDIS_MNEMONIC_INT3: return emit_breakpoint(e);
    case ZYDIS_MNEMONIC_INTO: return interrupt("if (f.of) ", 4);
    case ZYDIS_MNEMONIC_BOUND:
        e.line("const bool out = x86_out_of_bounds<{}>(ctx, base, {}, {});", Emitter::type(i.op[0].size), e.address(i.op[1]), e.value(i.op[0]));
        return interrupt("if (out) ", 5);
    case ZYDIS_MNEMONIC_UD0: case ZYDIS_MNEMONIC_UD1: case ZYDIS_MNEMONIC_UD2: case ZYDIS_MNEMONIC_HLT: case ZYDIS_MNEMONIC_SYSENTER: case ZYDIS_MNEMONIC_SYSEXIT: return trap();

    case ZYDIS_MNEMONIC_RDMSR: case ZYDIS_MNEMONIC_RDPMC:
        e.line("ctx.eax.u32 = ctx.edx.u32 = 0;");
        return privileged();
    case ZYDIS_MNEMONIC_MOV:                                                // control and debug registers: the others are of emit_move
        if (is_register(i.op[1]) && i.op[1].reg.value >= ZYDIS_REGISTER_TR0) e.assign(i.op[0], "0");
        return privileged();
    case ZYDIS_MNEMONIC_WRMSR: case ZYDIS_MNEMONIC_WBINVD: case ZYDIS_MNEMONIC_INVD: case ZYDIS_MNEMONIC_INVLPG: case ZYDIS_MNEMONIC_CLTS: case ZYDIS_MNEMONIC_LMSW:
    case ZYDIS_MNEMONIC_LGDT: case ZYDIS_MNEMONIC_LIDT: case ZYDIS_MNEMONIC_LLDT: case ZYDIS_MNEMONIC_LTR: return privileged();

    case ZYDIS_MNEMONIC_SGDT: case ZYDIS_MNEMONIC_SIDT: e.line("x86_store_table(ctx, base, {});", e.address(i.op[0])); return true;
    case ZYDIS_MNEMONIC_SLDT: case ZYDIS_MNEMONIC_STR: e.assign(i.op[0], "0"); return true;
    case ZYDIS_MNEMONIC_SMSW: e.assign(i.op[0], "kX86MachineStatus"); return true;
    case ZYDIS_MNEMONIC_ARPL: e.modify(i.op[0], [&](const std::string& old) { return fmt::format("x86_arpl<0x{:X}u>(f, {}, {})", e.needed(), old, e.value(i.op[1])); }); return true;

    case ZYDIS_MNEMONIC_PREFETCHNTA: case ZYDIS_MNEMONIC_PREFETCHT0: case ZYDIS_MNEMONIC_PREFETCHT1: case ZYDIS_MNEMONIC_PREFETCHT2: return true;
    case ZYDIS_MNEMONIC_SFENCE: e.line("x86_sfence();"); return true;
    default: break;
    }
    if (on_a_pentium_3(i.d.meta.isa_set)) return false;
    e.problem("not translated: {} (an instruction of {}, which the Pentium III does not have)", text(), ZydisISASetGetString(i.d.meta.isa_set));
    e.line("X86_TRAP(0x{:X}u, \"not translated: {}\");", i.address, text());
    return true;
}

}  // namespace nue::legacy::x86::tool
