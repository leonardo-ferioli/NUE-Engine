// The text of an instruction as an assembler reads it, in the syntax that ARM and Thumb share: adds, ldrbeq, push. A branch names the address it goes to; what else an
// instruction means, the address of a literal for one, stands behind a semicolon.
#include "a32/decode/format.hpp"

#include <bit>
#include <initializer_list>
#include <iterator>

namespace nue::legacy::arm::tool::a32 {

const char* op_name(Op op) {
    static constexpr const char* kNames[] = {
        "undefined", "and", "eor", "sub", "rsb", "add", "adc", "sbc", "rsc", "tst", "teq", "cmp", "cmn", "orr", "mov", "bic", "mvn", "mul", "mla", "umull", "umlal", "smull", "smlal",
        "swp", "swpb", "ldr", "ldrb", "ldrsb", "ldrh", "ldrsh", "ldrd", "str", "strb", "strh", "strd", "ldm", "stm", "b", "bl", "bx", "blx", "bl(1)", "bl(2)", "blx(2)", "svc", "bkpt",
        "mrs", "msr", "mrc", "mcr", "mrrc", "mcrr", "cdp", "ldc", "stc", "nop", "clz", "qadd", "qsub", "qdadd", "qdsub", "smla", "smul", "smlaw", "smulw", "smlal", "pld", "sxtb", "sxtb16",
        "sxth", "uxtb", "uxtb16", "uxth", "rev", "rev16", "revsh", "pkhbt", "pkhtb", "ssat", "ssat16", "usat", "usat16", "sel", "usad8", "smlad", "smlsd", "smlald", "smlsld", "smmla",
        "smmls", "umaal", "add16", "asx", "sax", "sub16", "add8", "sub8", "ldrex", "strex", "ldrexb", "strexb", "ldrexh", "strexh", "ldrexd", "strexd", "clrex", "cps", "setend", "srs",
        "rfe", "yield", "wfe", "wfi", "sev", "vmla", "vmls", "vnmla", "vnmls", "vmul", "vnmul", "vadd", "vsub", "vdiv", "vmov", "vabs", "vneg", "vsqrt", "vcmp", "vcmpe", "vcvt.f", "vcvt.fi",
        "vcvt.i", "vmov.rs", "vmov.sr", "vmov.rrd", "vmov.drr", "vmsr", "vmrs", "vldr", "vstr", "vldm", "vstm"};
    static_assert(std::size(kNames) == size_t(Op::Count));
    return op < Op::Count ? kNames[size_t(op)] : "?";
}

std::string text_register(int n) {
    if (n == 13) return "sp";
    if (n == 14) return "lr";
    if (n == 15) return "pc";
    return n < 0 || n > 15 ? "r?" : fmt::format("r{}", n);
}
std::string text_number(uint32_t v) { return v < 10 ? fmt::format("#{}", v) : fmt::format("#0x{:X}", v); }
std::string text_shift(const Instr& i) {
    static constexpr const char* kShifts[] = {"", "lsl", "lsr", "asr", "ror", "rrx"};
    if (i.shift == Shift::None) return "";
    if (i.shift == Shift::Rrx) return ", rrx";
    return fmt::format(", {} {}", kShifts[size_t(i.shift)], i.rs >= 0 ? text_register(i.rs) : fmt::format("#{}", i.amount));
}
std::string text_address(const Instr& i) {
    std::string offset;
    if (i.rm >= 0) offset = fmt::format(", {}{}{}", i.add ? "" : "-", text_register(i.rm), text_shift(i));
    else if (i.imm || !i.add || i.writeback) offset = fmt::format(", #{}{}", i.add ? "" : "-", text_number(i.imm).substr(1));
    const std::string base = text_register(i.rn);
    return i.pre ? fmt::format("[{}{}]{}", base, offset, i.writeback ? "!" : "") : fmt::format("[{}]{}", base, offset);
}

namespace {

std::string registers(uint32_t list) {                                  // {r0, r1, r4-r7, lr}
    std::string text;
    for (int n = 0; n < 16; ++n) {
        if (!(list >> n & 1)) continue;
        int last = n;
        while (last < 12 && (list >> (last + 1) & 1)) ++last;           // sp, lr and pc stand for themselves
        text += (text.empty() ? "" : ", ") + text_register(n);
        if (last > n + 1) text += "-" + text_register(last);
        else if (last == n + 1) text += ", " + text_register(last);
        if (last > n) n = last;
    }
    return "{" + text + "}";
}
void block(const Instr& i, Text& t) {
    const bool load = i.op == Op::Ldm;
    // push and pop are the names of what a stack does. One register in ARM state: an assembler makes another instruction of `pop {r0}`
    if (i.rn == 13 && i.writeback && !i.user && i.pre != load && i.add == load && (i.thumb || std::popcount(i.list) > 1)) {
        t.name = load ? "pop" : "push";
        t.operands = registers(i.list);
        return;
    }
    t.name += i.add ? (i.pre ? "ib" : "") : i.pre ? "db" : "da";
    t.operands = fmt::format("{}{}, {}{}", text_register(i.rn), i.writeback ? "!" : "", registers(i.list), i.user ? "^" : "");
}
void data(const Instr& i, Text& t) {
    std::string second = i.has_imm ? text_number(i.imm) : text_register(i.rm) + text_shift(i);
    if (i.op == Op::Mov && i.shift != Shift::None) {                    // a move that shifts has the shift's name
        t.name = i.shift == Shift::Rrx ? "rrx" : text_shift(i).substr(2, 3);
        second = i.thumb && i.rs >= 0 ? "" : text_register(i.rm) + (i.shift == Shift::Rrx ? "" : ", ");
        if (i.shift != Shift::Rrx) second += (i.rs >= 0 ? text_register(i.rs) : fmt::format("#{}", i.amount));
    }
    if (i.s && !i.compares()) t.name += "s";
    // Most of Thumb has one register for the result and the first operand, and names it once: `adds r0, r0, #1` is another encoding, the one with three operands.
    const bool once = i.thumb && i.rd == i.rn && i.op != Op::Rsb && i.raw >> 11 != 3;
    for (const int r : {int(i.rd), once ? -1 : int(i.rn)}) if (r >= 0) t.operands += text_register(r) + ", ";
    t.operands += second;
}
char half(bool top) { return top ? 't' : 'b'; }
std::string list(std::initializer_list<int> numbers) {
    std::string text;
    for (const int n : numbers) text += (text.empty() ? "" : ", ") + text_register(n);
    return text;
}

}  // namespace

std::string format(const Instr& i) {
    static constexpr const char* kConditions[] = {"eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", "", ""};
    Text t;
    t.name = op_name(i.op);
    if (i.target != kUnknown) {
        if (i.op == Op::B || i.op == Op::Bl || i.op == Op::Blx) t.operands = fmt::format("0x{:08X}", i.target & ~1u);
        else t.note = fmt::format("0x{:08X}", i.target);
    }
    if (i.data()) data(i, t);
    else if (i.loads() || i.stores()) {
        if (i.user) t.name += "t";
        t.operands = text_register(i.rd) + ", " + (i.rd2 >= 0 ? text_register(i.rd2) + ", " : "") + text_address(i);
    } else switch (i.op) {
        case Op::Undefined:
            t.name = i.thumb ? ".hword" : ".word";
            t.operands = i.thumb ? fmt::format("0x{:04X}", i.raw) : fmt::format("0x{:08X}", i.raw);
            if (i.why) t.note = i.why;
            break;
        case Op::BlFirst: case Op::BlSecond: case Op::BlxSecond:        // no assembler writes one half
            t.name = ".hword";
            t.operands = fmt::format("0x{:04X}", i.raw);
            t.note = i.op == Op::BlFirst ? fmt::format("bl, first half: lr = 0x{:08X}", i.imm) : fmt::format("{}, second half: lr + 0x{:X}", i.op == Op::BlSecond ? "bl" : "blx", i.imm);
            break;
        case Op::Ldm: case Op::Stm: block(i, t); break;
        case Op::Mul: case Op::Mla:
            if (i.s) t.name += "s";
            t.operands = i.thumb ? list({i.rd, i.rs, i.rm}) : list({i.rd, i.rm, i.rs});
            if (i.op == Op::Mla) t.operands += ", " + text_register(i.rn);
            break;
        case Op::Umull: case Op::Umlal: case Op::Smull: case Op::Smlal:
            if (i.s) t.name += "s";
            t.operands = list({i.rd, i.rd2, i.rm, i.rs});
            break;
        case Op::Smla: t.name += {half(i.x), half(i.y)}; t.operands = list({i.rd, i.rm, i.rs, i.rn}); break;
        case Op::Smul: t.name += {half(i.x), half(i.y)}; t.operands = list({i.rd, i.rm, i.rs}); break;
        case Op::Smlaw: t.name += half(i.y); t.operands = list({i.rd, i.rm, i.rs, i.rn}); break;
        case Op::Smulw: t.name += half(i.y); t.operands = list({i.rd, i.rm, i.rs}); break;
        case Op::Smlalxy: t.name += {half(i.x), half(i.y)}; t.operands = list({i.rd, i.rd2, i.rm, i.rs}); break;
        case Op::Qadd: case Op::Qsub: case Op::Qdadd: case Op::Qdsub: t.operands = list({i.rd, i.rm, i.rn}); break;
        case Op::Clz: t.operands = list({i.rd, i.rm}); break;
        case Op::Swp: case Op::Swpb: t.operands = fmt::format("{}, [{}]", list({i.rd, i.rm}), text_register(i.rn)); break;
        case Op::Pld: t.operands = text_address(i); break;
        case Op::B: case Op::Bl: break;
        case Op::Bx: t.operands = text_register(i.rm); break;
        case Op::Blx: if (i.rm >= 0) t.operands = text_register(i.rm); break;
        case Op::Svc: case Op::Bkpt: t.operands = text_number(i.imm); break;
        case Op::Mrs: t.operands = text_register(i.rd) + (i.saved ? ", spsr" : ", cpsr"); break;
        case Op::Msr:
            t.operands = i.saved ? "spsr_" : "cpsr_";
            for (const uint32_t bit : {3u, 2u, 1u, 0u}) if (i.fields >> bit & 1) t.operands += "cxsf"[bit];
            t.operands += ", " + (i.has_imm ? text_number(i.imm) : text_register(i.rm));
            break;
        case Op::Mrc: case Op::Mcr:
            t.operands = fmt::format("p{}, {}, {}, c{}, c{}, {}", i.cp, i.op1, i.op == Op::Mrc && i.rd == 15 ? "apsr_nzcv" : text_register(i.rd), i.crn, i.crm, i.op2);
            break;
        case Op::Mrrc: case Op::Mcrr: t.operands = fmt::format("p{}, {}, {}, c{}", i.cp, i.op1, list({i.rd, i.rd2}), i.crm); break;
        case Op::Cdp: t.operands = fmt::format("p{}, {}, c{}, c{}, c{}, {}", i.cp, i.op1, i.crd, i.crn, i.crm, i.op2); break;
        case Op::Ldc: case Op::Stc:
            if (i.wide) t.name += "l";
            t.operands = fmt::format("p{}, c{}, ", i.cp, i.crd) + (i.pre || i.writeback ? text_address(i) : fmt::format("[{}], {{{}}}", text_register(i.rn), i.imm));
            break;
        case Op::Nop: break;
        default: if (!text_v6(i, t)) t.note = fmt::format("{:08X}", i.raw); break;
    }
    std::string text = t.name + kConditions[i.cond & 15] + t.type;
    if (!t.operands.empty()) text += " " + t.operands;
    if (!t.note.empty()) text += " ; " + t.note;
    return text;
}

}  // namespace nue::legacy::arm::tool::a32
