// Arithmetic, logic, shifts and comparisons of the general registers, and the conditions of the branches that compare them.
//
// One text for the four processors: on the ones with 64 bits, 32-bit operations read the low halves and write the sign extension of their result (set32), and everything that is not arithmetic (logic, comparisons,
// branches, movz) works on 64 bits. What the VR4300 does with an operand that is not a sign-extended 32-bit number is what ares does (ares/n64/cpu/interpreter-ipu.cpp).
#include "emit/groups.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp {

static std::string number(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, v < 10 ? "%uu" : "0x%Xu", v);
    return text;
}
static std::string number64(uint64_t v) {
    char text[32];
    std::snprintf(text, sizeof text, v < 10 ? "%lluull" : "0x%llXull", static_cast<unsigned long long>(v));
    return text;
}

// a + b, a | b, a ^ b: without the operator when one side is $0.
static std::string join(const std::string& a, const char* op, const std::string& b, bool a_is_zero, bool b_is_zero) { return b_is_zero ? a : a_is_zero ? b : a + op + b; }

// add, addi, sub and their 64-bit forms raise an exception instead of writing a result that does not fit.
static void checked(Unit& u, const Instruction& i, unsigned to, const std::string& a, const std::string& b, bool subtract, bool wide) {
    const char* type = wide ? "uint64_t" : "uint32_t";
    u.line("{");
    u.line("    const %s a_ = %s, b_ = %s;", type, a.c_str(), b.c_str());
    u.line("    if (ops::integer::%s_overflows(a_, b_)) MIPS_OVERFLOW(%s, %s)", subtract ? "sub" : "add", u.place(i.address).c_str(), u.next_text().c_str());
    if (to) u.line("    else %s(ctx.r[%u], a_ %s b_);", wide ? "set64" : "set32", to, subtract ? "-" : "+");
    u.line("}");
}

bool emit_integer(Unit& u, const Instruction& i) {
    const bool wide = has_64_bits(u.profile);
    const unsigned rs = i.rs(), rt = i.rt(), rd = i.rd(), sa = i.sa();
    const std::string low = number(uint32_t(i.simm()));
    const auto write = [&](unsigned to, const std::string& value) { if (wide) u.write64(to, value); else u.write32(to, value); };
    const auto read = [&](unsigned n) { return wide ? Unit::gpr64(n) : u.read32(n); };
    const auto read_signed = [&](unsigned n) { return wide ? Unit::gpr64s(n) : u.read32s(n); };
    const auto logic = [&](unsigned to, const char* op, const std::string& b, bool b_is_zero) { write(to, join(read(rs), op, b, rs == 0, b_is_zero)); };
    const auto shift = [&](const char* op, unsigned by) { return by ? op + std::to_string(by) : std::string(); };

    switch (i.id) {
    // ---- 32 bits
    case RABBITIZER_INSTR_ID_cpu_addu: u.write32(rd, join(u.read32(rs), " + ", u.read32(rt), rs == 0, rt == 0)); return true;
    case RABBITIZER_INSTR_ID_cpu_subu: u.write32(rd, rt == 0 ? u.read32(rs) : u.read32(rs) + " - " + u.read32(rt)); return true;
    case RABBITIZER_INSTR_ID_cpu_add:
        if (rs == 0 || rt == 0) u.write32(rd, join(u.read32(rs), " + ", u.read32(rt), rs == 0, rt == 0));
        else checked(u, i, rd, u.read32(rs), u.read32(rt), false, false);
        return true;
    case RABBITIZER_INSTR_ID_cpu_sub:
        if (rt == 0) u.write32(rd, u.read32(rs));
        else checked(u, i, rd, u.read32(rs), u.read32(rt), true, false);
        return true;
    case RABBITIZER_INSTR_ID_cpu_addiu:
        if (const std::string whole = u.relocated(i, RelocationType::low16); !whole.empty()) u.write32(rt, join(u.read32(rs), " + ", "MIPS_LOW16(" + whole + ")", rs == 0, false));
        else u.write32(rt, join(u.read32(rs), " + ", low, rs == 0, i.imm() == 0));
        return true;
    case RABBITIZER_INSTR_ID_cpu_addi:
        if (rs == 0 || i.imm() == 0) u.write32(rt, join(u.read32(rs), " + ", low, rs == 0, i.imm() == 0));
        else checked(u, i, rt, u.read32(rs), low, false, false);
        return true;
    case RABBITIZER_INSTR_ID_cpu_lui:
        if (const std::string whole = u.relocated(i, RelocationType::high16); !whole.empty()) u.write32(rt, "MIPS_HIGH16(" + whole + ") << 16");
        else u.write32(rt, number(i.imm() << 16));
        return true;
    case RABBITIZER_INSTR_ID_cpu_sll: u.write32(rd, u.read32(rt) + shift(" << ", sa)); return true;
    case RABBITIZER_INSTR_ID_cpu_srl: case RABBITIZER_INSTR_ID_r4000allegrex_srl: u.write32(rd, u.read32(rt) + shift(" >> ", sa)); return true;
    case RABBITIZER_INSTR_ID_cpu_sra:                                                                   // the VR4300 shifts all 64 bits and keeps the low half
        u.write32(rd, "uint32_t(" + (u.profile == Profile::vr4300 ? Unit::gpr64s(rt) : u.read32s(rt)) + shift(" >> ", sa) + ")");
        return true;
    case RABBITIZER_INSTR_ID_cpu_sllv: u.write32(rd, u.read32(rt) + " << (" + u.read32(rs) + " & 31)"); return true;
    case RABBITIZER_INSTR_ID_cpu_srlv: case RABBITIZER_INSTR_ID_r4000allegrex_srlv: u.write32(rd, u.read32(rt) + " >> (" + u.read32(rs) + " & 31)"); return true;
    case RABBITIZER_INSTR_ID_cpu_srav:
        u.write32(rd, "uint32_t(" + (u.profile == Profile::vr4300 ? Unit::gpr64s(rt) : u.read32s(rt)) + " >> (" + u.read32(rs) + " & 31))");
        return true;

    // ---- the whole register
    case RABBITIZER_INSTR_ID_cpu_and: write(rd, read(rs) + " & " + read(rt)); return true;
    case RABBITIZER_INSTR_ID_cpu_or: logic(rd, " | ", read(rt), rt == 0); return true;
    case RABBITIZER_INSTR_ID_cpu_xor: logic(rd, " ^ ", read(rt), rt == 0); return true;
    case RABBITIZER_INSTR_ID_cpu_nor: write(rd, "~(" + join(read(rs), " | ", read(rt), rs == 0, rt == 0) + ")"); return true;
    case RABBITIZER_INSTR_ID_cpu_andi: write(rt, read(rs) + " & " + number(i.imm())); return true;
    case RABBITIZER_INSTR_ID_cpu_ori:
        if (const std::string whole = u.relocated(i, RelocationType::low16); !whole.empty()) logic(rt, " | ", "(" + whole + " & 0xFFFFu)", false);
        else logic(rt, " | ", number(i.imm()), i.imm() == 0);
        return true;
    case RABBITIZER_INSTR_ID_cpu_xori: logic(rt, " ^ ", number(i.imm()), i.imm() == 0); return true;
    case RABBITIZER_INSTR_ID_cpu_slt: u.write32(rd, read_signed(rs) + " < " + read_signed(rt) + " ? 1u : 0u"); return true;
    case RABBITIZER_INSTR_ID_cpu_sltu: u.write32(rd, read(rs) + " < " + read(rt) + " ? 1u : 0u"); return true;
    case RABBITIZER_INSTR_ID_cpu_slti: u.write32(rt, read_signed(rs) + " < " + std::to_string(i.simm()) + " ? 1u : 0u"); return true;
    case RABBITIZER_INSTR_ID_cpu_sltiu: u.write32(rt, read(rs) + " < " + (wide ? number64(uint64_t(int64_t(i.simm()))) : low) + " ? 1u : 0u"); return true;
    case RABBITIZER_INSTR_ID_cpu_movz: case RABBITIZER_INSTR_ID_cpu_movn:                                 // R5900, Allegrex
        if (rd) u.line("if (%s %s 0) %s(ctx.r[%u], %s);", read(rt).c_str(), i.id == RABBITIZER_INSTR_ID_cpu_movz ? "==" : "!=", wide ? "set64" : "set32", rd, read(rs).c_str());
        return true;
    default: break;
    }
    if (!wide) return false;

    // ---- 64 bits
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_daddu: u.write64(rd, join(Unit::gpr64(rs), " + ", Unit::gpr64(rt), rs == 0, rt == 0)); return true;
    case RABBITIZER_INSTR_ID_cpu_dsubu: u.write64(rd, rt == 0 ? Unit::gpr64(rs) : Unit::gpr64(rs) + " - " + Unit::gpr64(rt)); return true;
    case RABBITIZER_INSTR_ID_cpu_dadd: checked(u, i, rd, Unit::gpr64(rs), Unit::gpr64(rt), false, true); return true;
    case RABBITIZER_INSTR_ID_cpu_dsub: checked(u, i, rd, Unit::gpr64(rs), Unit::gpr64(rt), true, true); return true;
    case RABBITIZER_INSTR_ID_cpu_daddiu:
        if (const std::string whole = u.relocated(i, RelocationType::low16); !whole.empty()) u.write64(rt, Unit::gpr64(rs) + " + uint64_t(int64_t(int32_t(MIPS_LOW16(" + whole + "))))");
        else u.write64(rt, join(Unit::gpr64(rs), " + ", number64(uint64_t(int64_t(i.simm()))), rs == 0, i.imm() == 0));
        return true;
    case RABBITIZER_INSTR_ID_cpu_daddi: checked(u, i, rt, Unit::gpr64(rs), number64(uint64_t(int64_t(i.simm()))), false, true); return true;
    case RABBITIZER_INSTR_ID_cpu_dsll: u.write64(rd, Unit::gpr64(rt) + shift(" << ", sa)); return true;
    case RABBITIZER_INSTR_ID_cpu_dsrl: u.write64(rd, Unit::gpr64(rt) + shift(" >> ", sa)); return true;
    case RABBITIZER_INSTR_ID_cpu_dsra: u.write64(rd, "uint64_t(" + Unit::gpr64s(rt) + shift(" >> ", sa) + ")"); return true;
    case RABBITIZER_INSTR_ID_cpu_dsll32: u.write64(rd, Unit::gpr64(rt) + shift(" << ", sa + 32)); return true;
    case RABBITIZER_INSTR_ID_cpu_dsrl32: u.write64(rd, Unit::gpr64(rt) + shift(" >> ", sa + 32)); return true;
    case RABBITIZER_INSTR_ID_cpu_dsra32: u.write64(rd, "uint64_t(" + Unit::gpr64s(rt) + shift(" >> ", sa + 32) + ")"); return true;
    case RABBITIZER_INSTR_ID_cpu_dsllv: u.write64(rd, Unit::gpr64(rt) + " << (" + Unit::gpr32(rs) + " & 63)"); return true;
    case RABBITIZER_INSTR_ID_cpu_dsrlv: u.write64(rd, Unit::gpr64(rt) + " >> (" + Unit::gpr32(rs) + " & 63)"); return true;
    case RABBITIZER_INSTR_ID_cpu_dsrav: u.write64(rd, "uint64_t(" + Unit::gpr64s(rt) + " >> (" + Unit::gpr32(rs) + " & 63))"); return true;
    default: return false;
    }
}

bool condition_integer(Unit& u, const Instruction& i, std::string* out) {
    const bool wide = has_64_bits(u.profile);
    const auto against_zero = [&](const char* op, bool of_zero) { *out = i.rs() == 0 ? (of_zero ? "true" : "false") : (wide ? Unit::gpr64s(i.rs()) : u.read32s(i.rs())) + op + "0"; };
    const auto equal = [&](bool yes) {
        if (i.rs() == i.rt()) *out = yes ? "true" : "false";
        else *out = (wide ? Unit::gpr64(i.rs()) : u.read32(i.rs())) + (yes ? " == " : " != ") + (wide ? Unit::gpr64(i.rt()) : u.read32(i.rt()));
    };
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_beq: case RABBITIZER_INSTR_ID_cpu_beql: equal(true); return true;
    case RABBITIZER_INSTR_ID_cpu_bne: case RABBITIZER_INSTR_ID_cpu_bnel: equal(false); return true;
    case RABBITIZER_INSTR_ID_cpu_blez: case RABBITIZER_INSTR_ID_cpu_blezl: against_zero(" <= ", true); return true;
    case RABBITIZER_INSTR_ID_cpu_bgtz: case RABBITIZER_INSTR_ID_cpu_bgtzl: against_zero(" > ", false); return true;
    case RABBITIZER_INSTR_ID_cpu_bltz: case RABBITIZER_INSTR_ID_cpu_bltzl: case RABBITIZER_INSTR_ID_cpu_bltzal: case RABBITIZER_INSTR_ID_cpu_bltzall: against_zero(" < ", false); return true;
    case RABBITIZER_INSTR_ID_cpu_bgez: case RABBITIZER_INSTR_ID_cpu_bgezl: case RABBITIZER_INSTR_ID_cpu_bgezal: case RABBITIZER_INSTR_ID_cpu_bgezall: against_zero(" >= ", true); return true;
    case RABBITIZER_INSTR_ID_cpu_bc0t: case RABBITIZER_INSTR_ID_cpu_bc0tl: *out = "MIPS_COP0_CONDITION()"; return true;
    case RABBITIZER_INSTR_ID_cpu_bc0f: case RABBITIZER_INSTR_ID_cpu_bc0fl: *out = "!MIPS_COP0_CONDITION()"; return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
