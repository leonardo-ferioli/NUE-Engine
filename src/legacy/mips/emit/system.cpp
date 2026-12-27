// What leaves the guest: system calls, break, traps, coprocessor 0. All of it is the bridge's to answer (host.hpp); the text only says where, with what, and where the program goes on.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

static bool trap(Unit& u, const Instruction& i) {
    const bool wide = has_64_bits(u.profile);
    const auto read = [&](unsigned n) { return wide ? Unit::gpr64(n) : u.read32(n); };
    const auto read_signed = [&](unsigned n) { return wide ? Unit::gpr64s(n) : u.read32s(n); };
    const std::string number = std::to_string(i.simm());
    const std::string number_unsigned = wide ? "uint64_t(int64_t(" + number + "))" : "uint32_t(" + number + ")";
    std::string when;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_tge: when = read_signed(i.rs()) + " >= " + read_signed(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_tgeu: when = read(i.rs()) + " >= " + read(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_tlt: when = read_signed(i.rs()) + " < " + read_signed(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_tltu: when = read(i.rs()) + " < " + read(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_teq: when = read(i.rs()) + " == " + read(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_tne: when = read(i.rs()) + " != " + read(i.rt()); break;
    case RABBITIZER_INSTR_ID_cpu_tgei: when = read_signed(i.rs()) + " >= " + number; break;
    case RABBITIZER_INSTR_ID_cpu_tgeiu: when = read(i.rs()) + " >= " + number_unsigned; break;
    case RABBITIZER_INSTR_ID_cpu_tlti: when = read_signed(i.rs()) + " < " + number; break;
    case RABBITIZER_INSTR_ID_cpu_tltiu: when = read(i.rs()) + " < " + number_unsigned; break;
    case RABBITIZER_INSTR_ID_cpu_teqi: when = read_signed(i.rs()) + " == " + number; break;
    case RABBITIZER_INSTR_ID_cpu_tnei: when = read_signed(i.rs()) + " != " + number; break;
    default: return false;
    }
    u.line("if (%s) MIPS_TRAP(%s, %s)", when.c_str(), u.place(i.address).c_str(), u.next_text().c_str());
    return true;
}

bool emit_system(Unit& u, const Instruction& i) {
    const std::string here = u.place(i.address), next = u.next_text();
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_syscall: u.line("MIPS_SYSCALL(%s, 0x%X, %s)", here.c_str(), i.code(), next.c_str()); return true;
    case RABBITIZER_INSTR_ID_cpu_break: u.line("MIPS_BREAK(%s, 0x%X, %s)", here.c_str(), i.code(), next.c_str()); return true;
    // Registers by number. A 32-bit move gives the host the sign extension on a 64-bit processor, as the register gets it.
    case RABBITIZER_INSTR_ID_cpu_mfc0: u.write32(i.rt(), "uint32_t(MIPS_COP0_READ(" + std::to_string(i.rd()) + "))"); return true;
    case RABBITIZER_INSTR_ID_cpu_dmfc0:
        if (!has_64_bits(u.profile)) return false;
        u.write64(i.rt(), "MIPS_COP0_READ(" + std::to_string(i.rd()) + ")");
        return true;
    case RABBITIZER_INSTR_ID_cpu_mtc0: u.line("MIPS_COP0_WRITE(%u, %s);", i.rd(), has_64_bits(u.profile) ? ("uint64_t(int64_t(" + Unit::gpr32s(i.rt()) + "))").c_str() : u.read32(i.rt()).c_str()); return true;
    case RABBITIZER_INSTR_ID_cpu_dmtc0:
        if (!has_64_bits(u.profile)) return false;
        u.line("MIPS_COP0_WRITE(%u, %s);", i.rd(), Unit::gpr64(i.rt()).c_str());
        return true;
    // After eret and rfe ctx.pc may be somewhere else: the driver ends the function after an eret (function.cpp)
    case RABBITIZER_INSTR_ID_cpu_rfe: case RABBITIZER_INSTR_ID_cpu_eret: case RABBITIZER_INSTR_ID_r5900_ei: case RABBITIZER_INSTR_ID_r5900_di:
    case RABBITIZER_INSTR_ID_cpu_tlbr: case RABBITIZER_INSTR_ID_cpu_tlbwi: case RABBITIZER_INSTR_ID_cpu_tlbwr: case RABBITIZER_INSTR_ID_cpu_tlbp:
        u.line("MIPS_COP0(%s, 0x%08Xu, %s)", here.c_str(), i.word, next.c_str());
        return true;
    default: return trap(u, i);
    }
}

}  // namespace nue::legacy::mips::recomp
