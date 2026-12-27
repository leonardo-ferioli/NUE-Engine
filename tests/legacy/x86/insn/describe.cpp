#include "forms.hpp"

#include <cstdio>

namespace insn {
namespace tool = nue::legacy::x86::tool;

Bytes operator+(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
Bytes word_bytes(uint32_t v) { return {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; }

namespace {
nue::legacy::x86::Program program_of(const Bytes& bytes) {
    nue::legacy::x86::Program p;
    p.sections.push_back({".text", kCode, uint32_t(bytes.size()), true, false, bytes});
    return p;
}
int number(ZydisRegister r) { return r >= ZYDIS_REGISTER_EAX && r <= ZYDIS_REGISTER_EDI ? int(r - ZYDIS_REGISTER_EAX) : -1; }
int index_of(const ZydisDecodedOperand& o) { return ZydisRegisterGetId(o.reg.value) & 7; }                  // the processor's number of a register of any size
bool is_mm(const ZydisDecodedOperand& o) { return is_register(o) && o.reg.value >= ZYDIS_REGISTER_MM0 && o.reg.value <= ZYDIS_REGISTER_MM7; }
bool is_xmm(const ZydisDecodedOperand& o) { return is_register(o) && o.reg.value >= ZYDIS_REGISTER_XMM0 && o.reg.value <= ZYDIS_REGISTER_XMM7; }
bool is_x87(const Insn& i) {
    const ZydisISASet set = i.d.meta.isa_set;
    return set == ZYDIS_ISA_SET_X87 || set == ZYDIS_ISA_SET_FCMOV || set == ZYDIS_ISA_SET_FCOMI || i.mnemonic() == ZYDIS_MNEMONIC_FXSAVE || i.mnemonic() == ZYDIS_MNEMONIC_FXRSTOR;
}
bool is_string(const Insn& i) { return i.d.meta.category == ZYDIS_CATEGORY_STRINGOP; }

// Sets of the processor that is translated. What the oracle leaves out of them, and why, is in excluded().
bool on_this_processor(ZydisISASet set) {
    switch (set) {
    case ZYDIS_ISA_SET_I86: case ZYDIS_ISA_SET_I186: case ZYDIS_ISA_SET_I286PROTECTED: case ZYDIS_ISA_SET_I286REAL: case ZYDIS_ISA_SET_I386: case ZYDIS_ISA_SET_I486: case ZYDIS_ISA_SET_I486REAL:
    case ZYDIS_ISA_SET_PENTIUMREAL: case ZYDIS_ISA_SET_PENTIUMMMX: case ZYDIS_ISA_SET_PPRO: case ZYDIS_ISA_SET_FAT_NOP: case ZYDIS_ISA_SET_LAHF: case ZYDIS_ISA_SET_PAUSE: case ZYDIS_ISA_SET_CMOV:
    case ZYDIS_ISA_SET_FCMOV: case ZYDIS_ISA_SET_FCOMI: case ZYDIS_ISA_SET_X87: case ZYDIS_ISA_SET_FXSAVE: case ZYDIS_ISA_SET_SSE: case ZYDIS_ISA_SET_SSEMXCSR: case ZYDIS_ISA_SET_SSE_PREFETCH: return true;
    default: return false;
    }
}
// Selectors are the system's own on the host; ports, tables, the interrupt flag and halt belong to ring 0, where the console runs its programs and the oracle does not.
// cpuid and rdtsc answer what the console would. Jumps are in the sequences, because they need a place to go to.
bool excluded(const Insn& i) {
    switch (i.d.meta.category) {
    case ZYDIS_CATEGORY_CALL: case ZYDIS_CATEGORY_RET: case ZYDIS_CATEGORY_COND_BR: case ZYDIS_CATEGORY_UNCOND_BR: case ZYDIS_CATEGORY_IO: case ZYDIS_CATEGORY_IOSTRINGOP: case ZYDIS_CATEGORY_SEGOP:
    case ZYDIS_CATEGORY_SYSCALL: case ZYDIS_CATEGORY_SYSRET: return true;
    default: break;
    }
    for (unsigned n = 0; n < i.operands(); ++n)
        if (is_register(i.op[n])) {
            const ZydisRegisterClass c = ZydisRegisterGetClass(i.op[n].reg.value);
            if (c == ZYDIS_REGCLASS_SEGMENT || c == ZYDIS_REGCLASS_CONTROL || c == ZYDIS_REGCLASS_DEBUG || c == ZYDIS_REGCLASS_TEST) return true;
        }
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_CLI: case ZYDIS_MNEMONIC_STI: case ZYDIS_MNEMONIC_HLT: case ZYDIS_MNEMONIC_CPUID: case ZYDIS_MNEMONIC_RDTSC: case ZYDIS_MNEMONIC_RDMSR: case ZYDIS_MNEMONIC_WRMSR:
    case ZYDIS_MNEMONIC_RDPMC: case ZYDIS_MNEMONIC_INVD: case ZYDIS_MNEMONIC_WBINVD: case ZYDIS_MNEMONIC_INVLPG: case ZYDIS_MNEMONIC_CLTS: case ZYDIS_MNEMONIC_LMSW: case ZYDIS_MNEMONIC_SMSW:
    case ZYDIS_MNEMONIC_LGDT: case ZYDIS_MNEMONIC_LIDT: case ZYDIS_MNEMONIC_LLDT: case ZYDIS_MNEMONIC_LTR: case ZYDIS_MNEMONIC_SGDT: case ZYDIS_MNEMONIC_SIDT: case ZYDIS_MNEMONIC_SLDT:
    case ZYDIS_MNEMONIC_STR: case ZYDIS_MNEMONIC_LAR: case ZYDIS_MNEMONIC_LSL: case ZYDIS_MNEMONIC_VERR: case ZYDIS_MNEMONIC_VERW: case ZYDIS_MNEMONIC_RSM: case ZYDIS_MNEMONIC_LDS:
    case ZYDIS_MNEMONIC_LES: case ZYDIS_MNEMONIC_LSS: case ZYDIS_MNEMONIC_LFS: case ZYDIS_MNEMONIC_LGS: case ZYDIS_MNEMONIC_INT: case ZYDIS_MNEMONIC_INT1: case ZYDIS_MNEMONIC_IRET:
    case ZYDIS_MNEMONIC_IRETD: case ZYDIS_MNEMONIC_SYSENTER: case ZYDIS_MNEMONIC_SYSEXIT: case ZYDIS_MNEMONIC_UD0: case ZYDIS_MNEMONIC_UD1: return true;
    default: return false;
    }
}

void describe_shift(const Insn& i, Case& how) {
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_SHL: case ZYDIS_MNEMONIC_SHR: how.shift = Shift::Out; break;
    case ZYDIS_MNEMONIC_SAR: how.shift = Shift::Arithmetic; break;
    case ZYDIS_MNEMONIC_ROL: case ZYDIS_MNEMONIC_ROR: case ZYDIS_MNEMONIC_RCL: case ZYDIS_MNEMONIC_RCR: how.shift = Shift::Around; break;
    case ZYDIS_MNEMONIC_SHLD: case ZYDIS_MNEMONIC_SHRD: how.shift = Shift::Double; break;
    default: return;
    }
    const ZydisDecodedOperand& by = i.op[how.shift == Shift::Double ? 2 : 1];
    how.flags = 0x8D5;                                                  // open_flags() of compare.cpp takes away what the count leaves open
    how.count = is_immediate(by) ? uint8_t(by.imm.value.u & 31) : kInCl;
    if (!is_immediate(by) && how.hold[1] == Hold::Any) how.hold[1] = how.shift == Shift::Double && how.bits == 16 ? Hold::Count16 : Hold::Count;
}

Plant integer_plant(unsigned bits) { return bits == 8 ? Plant::Int8 : bits == 16 ? Plant::Int16 : bits == 64 ? Plant::Int64 : Plant::Int32; }
Plant plant_of(const Insn& i, const ZydisDecodedOperand& o) {
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_FLDCW: return Plant::Control;
    case ZYDIS_MNEMONIC_LDMXCSR: return Plant::Mxcsr;
    case ZYDIS_MNEMONIC_FLDENV: return Plant::Environment;
    case ZYDIS_MNEMONIC_FRSTOR: return Plant::Save;
    case ZYDIS_MNEMONIC_FXRSTOR: return Plant::Image;
    case ZYDIS_MNEMONIC_FBLD: return Plant::Digits;
    case ZYDIS_MNEMONIC_BOUND: return Plant::Bounds;
    case ZYDIS_MNEMONIC_CMPXCHG: return Plant::Accumulator;
    case ZYDIS_MNEMONIC_CMPXCHG8B: return Plant::Pair;
    default: break;
    }
    if ((o.actions & ZYDIS_OPERAND_ACTION_MASK_READ) == 0) return Plant::None;
    switch (o.element_type) {
    case ZYDIS_ELEMENT_TYPE_FLOAT32: return o.size == 32 ? Plant::Float : Plant::Floats;
    case ZYDIS_ELEMENT_TYPE_FLOAT64: return Plant::Double;
    case ZYDIS_ELEMENT_TYPE_FLOAT80: return Plant::Ten;
    default: return o.size == 128 ? Plant::Floats : o.size > 64 ? Plant::None : integer_plant(o.size);
    }
}

void describe_unit(const Insn& i, Case& how) {
    bool mm = false, xmm = false;
    for (unsigned n = 0; n < i.d.operand_count; ++n) { mm = mm || is_mm(i.op[n]); xmm = xmm || is_xmm(i.op[n]); }
    if (is_x87(i)) how.unit = Unit::X87;
    if (mm || i.mnemonic() == ZYDIS_MNEMONIC_EMMS) how.unit = xmm ? Unit::Mixed : Unit::Mmx;
    else if (xmm) how.unit = Unit::Sse;
    if (xmm) {                                                          // the lanes that an operation can turn into NaNs
        how.d = is_xmm(i.op[0]) ? uint8_t(i.op[0].reg.value - ZYDIS_REGISTER_XMM0) : 0xFF;
        how.s = i.operands() > 1 && is_xmm(i.op[1]) ? uint8_t(i.op[1].reg.value - ZYDIS_REGISTER_XMM0) : 0xFF;
    }
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_FSIN: case ZYDIS_MNEMONIC_FCOS: case ZYDIS_MNEMONIC_FSINCOS: case ZYDIS_MNEMONIC_FPTAN: how.unit = Unit::Angle; how.rule = Rule::Near; how.runs = 160; break;
    case ZYDIS_MNEMONIC_F2XM1: case ZYDIS_MNEMONIC_FYL2XP1: how.unit = Unit::Fraction; how.rule = Rule::Near; how.runs = 160; break;
    case ZYDIS_MNEMONIC_FYL2X: case ZYDIS_MNEMONIC_FPATAN: how.rule = Rule::Near; how.runs = 160; break;
    case ZYDIS_MNEMONIC_FWAIT: how.unit = Unit::Pending; break;
    case ZYDIS_MNEMONIC_FCOM: case ZYDIS_MNEMONIC_FCOMP: case ZYDIS_MNEMONIC_FCOMPP: case ZYDIS_MNEMONIC_FUCOM: case ZYDIS_MNEMONIC_FUCOMP: case ZYDIS_MNEMONIC_FUCOMPP: case ZYDIS_MNEMONIC_FICOM:
    case ZYDIS_MNEMONIC_FICOMP: case ZYDIS_MNEMONIC_FTST: case ZYDIS_MNEMONIC_FXAM:
    case ZYDIS_MNEMONIC_FPREM: case ZYDIS_MNEMONIC_FPREM1: case ZYDIS_MNEMONIC_FINCSTP: case ZYDIS_MNEMONIC_FDECSTP: how.c1 = 1; break;
    // The manual says that these clear C1. A Xeon leaves it.
    case ZYDIS_MNEMONIC_FCOMI: case ZYDIS_MNEMONIC_FCOMIP: case ZYDIS_MNEMONIC_FUCOMI: case ZYDIS_MNEMONIC_FUCOMIP: how.c1 = 2; break;
    case ZYDIS_MNEMONIC_FNSTSW: how.status = 1; break;
    case ZYDIS_MNEMONIC_FNSTENV: case ZYDIS_MNEMONIC_FNSAVE: case ZYDIS_MNEMONIC_FXSAVE: how.status = 2; break;
    case ZYDIS_MNEMONIC_RCPPS: case ZYDIS_MNEMONIC_RCPSS: case ZYDIS_MNEMONIC_RSQRTPS: case ZYDIS_MNEMONIC_RSQRTSS: how.rule = Rule::Estimate; break;
    case ZYDIS_MNEMONIC_ADDPS: case ZYDIS_MNEMONIC_ADDSS: case ZYDIS_MNEMONIC_SUBPS: case ZYDIS_MNEMONIC_SUBSS: case ZYDIS_MNEMONIC_MULPS: case ZYDIS_MNEMONIC_MULSS: case ZYDIS_MNEMONIC_DIVPS:
    case ZYDIS_MNEMONIC_DIVSS: case ZYDIS_MNEMONIC_SQRTPS: case ZYDIS_MNEMONIC_SQRTSS: how.rule = Rule::Sums; break;
    default: break;
    }
}

// Registers that instructions use without a memory operand of their own.
void describe_registers(const Insn& i, Case& how) {
    const auto free = [&](int r, Hold h) { if (how.hold[r] == Hold::Any) how.hold[r] = h; };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_DIV: case ZYDIS_MNEMONIC_IDIV:
        if (how.bits == 8) free(0, Hold::High8);
        else free(2, Hold::High);
        break;
    case ZYDIS_MNEMONIC_CMPXCHG:
        if (is_register(i.op[0]) && index_of(i.op[0])) free(index_of(i.op[0]), Hold::Accumulator);
        break;
    case ZYDIS_MNEMONIC_LOOP: case ZYDIS_MNEMONIC_LOOPE: case ZYDIS_MNEMONIC_LOOPNE: case ZYDIS_MNEMONIC_JECXZ: case ZYDIS_MNEMONIC_JCXZ: free(1, Hold::Turns); break;
    case ZYDIS_MNEMONIC_POPF: case ZYDIS_MNEMONIC_POPFD: how.plant = Plant::Flags; break;
    case ZYDIS_MNEMONIC_ENTER: case ZYDIS_MNEMONIC_LEAVE: how.hold[5] = Hold::Pointer; break;
    default: break;
    }
    // With a register as index, bt reaches as far as the index says.
    const bool bit = i.mnemonic() == ZYDIS_MNEMONIC_BT || i.mnemonic() == ZYDIS_MNEMONIC_BTS || i.mnemonic() == ZYDIS_MNEMONIC_BTR || i.mnemonic() == ZYDIS_MNEMONIC_BTC;
    if (bit && is_memory(i.op[0]) && is_register(i.op[1])) free(index_of(i.op[1]), Hold::Bit);
    if (is_string(i)) {
        how.plant = Plant::Strings;
        how.backwards = !how.fs;                                        // downwards from an offset that small is over the end of the segment
        how.element = uint8_t(how.bytes);
        how.runs = 200;
        for (unsigned n = 0; n < i.d.raw.prefix_count; ++n) if ((i.d.raw.prefixes[n].value & 0xFE) == 0xF2) how.hold[1] = Hold::Repeat;
    }
}
}  // namespace

Insn decode(const Bytes& bytes) {
    const nue::legacy::x86::Program p = program_of(bytes);
    Insn i = tool::Decoder(p).at(kCode);
    if (i.valid && i.d.length != bytes.size()) i.valid = false;
    return i;
}
Insn first(Bytes bytes) {
    bytes.resize(bytes.size() + ZYDIS_MAX_INSTRUCTION_LENGTH);
    const nue::legacy::x86::Program p = program_of(bytes);
    return tool::Decoder(p).at(kCode);
}
std::string text_of(const Bytes& bytes) {
    const nue::legacy::x86::Program p = program_of(bytes);
    const tool::Decoder decoder(p);
    std::string s;
    for (uint32_t at = 0; at < bytes.size();) {
        const Insn i = decoder.at(kCode + at);
        if (!i.valid) return s + "?";
        s += (s.empty() ? "" : "; ") + decoder.text(i);
        at += i.d.length;
    }
    return s;
}

Suite suite_of(const Insn& i) {
    if (!i.valid || !on_this_processor(i.d.meta.isa_set) || excluded(i)) return Suite::None;
    if (is_string(i)) return Suite::String;
    if (is_x87(i)) return Suite::X87;
    if (i.mnemonic() == ZYDIS_MNEMONIC_EMMS) return Suite::Mmx;
    bool xmm = false;
    for (unsigned n = 0; n < i.d.operand_count; ++n) {
        if (is_mm(i.op[n])) return Suite::Mmx;
        xmm = xmm || is_xmm(i.op[n]);
    }
    const ZydisISASet set = i.d.meta.isa_set;
    return xmm || set == ZYDIS_ISA_SET_SSE || set == ZYDIS_ISA_SET_SSEMXCSR || set == ZYDIS_ISA_SET_SSE_PREFETCH ? Suite::Sse : Suite::Integer;
}

bool describe(const Insn& i, Case& how) {
    how.hold[4] = Hold::Stack;
    if (i.d.cpu_flags) how.flags = 0x8D5 & ~i.d.cpu_flags->undefined;
    else how.flags = 0x8D5;
    how.bits = uint8_t(i.operands() && i.op[0].size <= 32 ? i.op[0].size : 32);
    how.element = uint8_t(how.bits / 8);
    // Every register that forms an address, also of an operand that the text does not show: push, xlat, movs, maskmovq.
    for (unsigned n = 0; n < i.d.operand_count; ++n) {
        const ZydisDecodedOperand& o = i.op[n];
        if (!is_memory(o) || o.mem.type == ZYDIS_MEMOP_TYPE_AGEN) continue;
        const int base = number(o.mem.base), index = number(o.mem.index);
        if (base >= 0 && base != 4) how.hold[base] = Hold::Pointer;
        if (index >= 0) {
            if (index == base) return false;
            if (how.hold[index] == Hold::Any) how.hold[index] = Hold::Index;
        }
        if (o.mem.segment == ZYDIS_REGISTER_FS) how.fs = 1;
        if (how.operand) continue;                                      // the first one is what the instruction is about
        how.operand = 1;
        how.base = base < 0 ? 0xFF : uint8_t(base);
        how.index = index < 0 ? 0xFF : uint8_t(index);
        how.scale = o.mem.scale ? o.mem.scale : uint8_t(1);
        how.displacement = uint32_t(o.mem.disp.value);
        how.bytes = uint16_t(o.size / 8);
        how.plant = plant_of(i, o);
        // What has to stand at a multiple of its size: the 128 bits of all but movups; and what is locked, since systems punish an access that goes over two lines.
        if ((o.size == 128 && i.mnemonic() != ZYDIS_MNEMONIC_MOVUPS) || i.mnemonic() == ZYDIS_MNEMONIC_FXSAVE || i.mnemonic() == ZYDIS_MNEMONIC_FXRSTOR) how.align = 16;
        if (i.has(ZYDIS_ATTRIB_HAS_LOCK) || i.mnemonic() == ZYDIS_MNEMONIC_XCHG) how.align = uint8_t(how.bytes);
        if (how.align > 1) {
            if (index >= 0) how.hold[index] = Hold::Aligned;
            if (base < 0 && how.displacement % how.align) return false;
        }
    }
    // An offset into the block that fs begins with. Not a negative one: the processor lets nothing go over the end of the segment, and here everything does.
    if (how.fs) for (Hold& h : how.hold) if (h == Hold::Pointer || h == Hold::Index) h = Hold::Offset;
    describe_unit(i, how);
    describe_registers(i, how);
    describe_shift(i, how);
    // An index of bt, or a count of 16 bits, that is an address as well.
    const bool bit = i.mnemonic() == ZYDIS_MNEMONIC_BT || i.mnemonic() == ZYDIS_MNEMONIC_BTS || i.mnemonic() == ZYDIS_MNEMONIC_BTR || i.mnemonic() == ZYDIS_MNEMONIC_BTC;
    if (bit && how.operand && is_register(i.op[1]) && how.hold[index_of(i.op[1])] != Hold::Bit) return false;
    if (how.shift == Shift::Double && how.bits == 16) {
        if (how.count == kInCl ? how.hold[1] != Hold::Count16 : how.count > 16) return false;
    }
    return true;
}

bool Forms::add(const Bytes& bytes) {
    const Insn i = decode(bytes);
    if (suite_of(i) != suite) return false;
    Case how;
    if (!describe(i, how)) return false;
    if (!seen_.insert(bytes).second) return false;
    add(bytes, how);
    return true;
}
// The nop keeps the ret from being the second half of `push; ret`, which the recompiler takes for the jump that it is.
void Forms::add(const Bytes& bytes, const Case& how) { add(bytes + Bytes{0x90, 0xC3}, uint32_t(bytes.size()), how, {}); }
void Forms::add(const Bytes& bytes, uint32_t exit, const Case& how, std::vector<Inner> functions) {
    Form f{bytes, exit, std::move(functions), how};
    std::string text = text_of(Bytes(bytes.begin(), bytes.begin() + ptrdiff_t(exit)));
    if (text.size() >= sizeof(f.how.text)) text = text.substr(0, sizeof(f.how.text) - 4) + "...";
    std::snprintf(f.how.text, sizeof(f.how.text), "%s", text.c_str());
    f.how.seed = uint32_t(all.size()) * 2 + 1;
    all.push_back(std::move(f));
}

}  // namespace insn
