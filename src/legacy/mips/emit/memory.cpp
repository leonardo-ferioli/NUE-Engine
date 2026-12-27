// Loads and stores of the general registers. Which form an access gets (any address, memory, a device) is decided by Unit::where; the two halves of an unaligned access are functions of ops/unaligned.hpp.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

// lwl, lwr, ldl, ldr: the aligned word is read whole, and the bytes on one side of the address go into the register. rt is the value on its way when a load of the same register came just before (delay.cpp), so
// it is not read through read32.
static bool load_part(Unit& u, const Instruction& i, const char* name, unsigned bits) {
    const std::string form = std::string(u.where(i) == Place::memory ? "MIPS_RAM_LOAD_U" : "MIPS_LOAD_U") + std::to_string(bits);
    const char* aligned = bits == 64 ? "~7u" : "~3u";
    if (i.rt() == 0) u.line("(void)%s((%s) & %s);", form.c_str(), u.address(i).c_str(), aligned);
    else u.line("{ const uint32_t at_ = %s; ops::unaligned::%s<MIPS_MEMORY::big_endian>(ctx.r[%u], %s(at_ & %s), at_); }", u.address(i).c_str(), name, i.rt(), form.c_str(), aligned);
    return true;
}
// swl, swr, sdl, sdr: only the bytes on one side of the address are written, in pieces of 1, 2, 4 or 8 bytes, each aligned.
static bool store_part(Unit& u, const Instruction& i, const char* name, unsigned bits) {
    const char* form = u.where(i) == Place::memory ? "MIPS_RAM_STORE" : "MIPS_STORE";
    u.line("ops::unaligned::%s<MIPS_MEMORY::big_endian>(%s, %s, [&](uint32_t to_, auto part_) { %s(decltype(part_), to_, part_); });", name,
           (bits == 64 ? Unit::gpr64(i.rt()) : u.read32(i.rt())).c_str(), u.address(i).c_str(), form);
    return true;
}
// A store that only happens when nothing came between it and the ll before. One guest thread runs at a time, so what comes between is the system's to say: it clears ll_bit when it switches threads or returns
// from an interrupt.
static bool store_conditional(Unit& u, const Instruction& i, unsigned bits) {
    u.line("{");
    u.line("    const bool linked_ = ctx.ll_bit != 0;");
    u.line("    if (linked_) { %s; }", u.store(i, bits, bits == 64 ? Unit::gpr64(i.rt()) : u.read32(i.rt())).c_str());
    if (i.rt()) u.line("    set32(ctx.r[%u], linked_ ? 1u : 0u);", i.rt());
    u.line("}");
    return true;
}

bool emit_memory(Unit& u, const Instruction& i) {
    const bool wide = has_64_bits(u.profile), linked = u.profile == Profile::vr4300 || u.profile == Profile::allegrex;
    const unsigned rt = i.rt();
    const auto stored = [&](unsigned bits) { u.line("%s;", u.store(i, bits, bits == 64 ? Unit::gpr64(rt) : u.read32(rt)).c_str()); return true; };
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_lb: u.write32(rt, "uint32_t(int8_t(" + u.load(i, 8) + "))"); return true;
    case RABBITIZER_INSTR_ID_cpu_lbu: u.write32(rt, u.load(i, 8)); return true;
    case RABBITIZER_INSTR_ID_cpu_lh: u.write32(rt, "uint32_t(int16_t(" + u.load(i, 16) + "))"); return true;
    case RABBITIZER_INSTR_ID_cpu_lhu: u.write32(rt, u.load(i, 16)); return true;
    case RABBITIZER_INSTR_ID_cpu_lw: u.write32(rt, u.load(i, 32)); return true;
    case RABBITIZER_INSTR_ID_cpu_sb: return stored(8);
    case RABBITIZER_INSTR_ID_cpu_sh: return stored(16);
    case RABBITIZER_INSTR_ID_cpu_sw: return stored(32);
    case RABBITIZER_INSTR_ID_cpu_lwl: return load_part(u, i, "lwl", 32);
    case RABBITIZER_INSTR_ID_cpu_lwr: return load_part(u, i, "lwr", 32);
    case RABBITIZER_INSTR_ID_cpu_swl: return store_part(u, i, "swl", 32);
    case RABBITIZER_INSTR_ID_cpu_swr: return store_part(u, i, "swr", 32);
    case RABBITIZER_INSTR_ID_cpu_ll:
        if (!linked) return false;
        u.line("ctx.ll_bit = 1;");
        u.write32(rt, u.load(i, 32));
        return true;
    case RABBITIZER_INSTR_ID_cpu_sc: return linked && store_conditional(u, i, 32);
    case RABBITIZER_INSTR_ID_cpu_sync: case RABBITIZER_INSTR_ID_r5900_sync_p: u.line("MIPS_SYNC();"); return true;
    case RABBITIZER_INSTR_ID_cpu_cache: case RABBITIZER_INSTR_ID_cpu_pref: return true;                   // there are no caches to keep: memory is what the last store left
    default: break;
    }
    if (!wide) return false;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_lwu: u.write64(rt, "uint64_t(" + u.load(i, 32) + ")"); return true;
    case RABBITIZER_INSTR_ID_cpu_ld: u.write64(rt, u.load(i, 64)); return true;
    case RABBITIZER_INSTR_ID_cpu_sd: return stored(64);
    case RABBITIZER_INSTR_ID_cpu_ldl: return load_part(u, i, "ldl", 64);
    case RABBITIZER_INSTR_ID_cpu_ldr: return load_part(u, i, "ldr", 64);
    case RABBITIZER_INSTR_ID_cpu_sdl: return store_part(u, i, "sdl", 64);
    case RABBITIZER_INSTR_ID_cpu_sdr: return store_part(u, i, "sdr", 64);
    case RABBITIZER_INSTR_ID_cpu_lld:
        if (!linked) return false;
        u.line("ctx.ll_bit = 1;");
        u.write64(rt, u.load(i, 64));
        return true;
    case RABBITIZER_INSTR_ID_cpu_scd: return linked && store_conditional(u, i, 64);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
