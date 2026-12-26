// The text of an instruction. Short for now: the name, the condition and the word. The package arm-a32-decode writes operands as an assembler does.
#include "a32/instr.hpp"

#include <cstdio>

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

std::string format(const Instr& i) {
    static constexpr const char* kConditions[] = {"eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", "", ""};
    char text[96];
    int n = std::snprintf(text, sizeof text, "%s%s%s", op_name(i.op), i.s && i.data() && !i.compares() ? "s" : "", kConditions[i.cond & 15]);
    if (i.target != kUnknown) std::snprintf(text + n, sizeof text - size_t(n), " %08X", i.target);
    return text;
}

}  // namespace nue::legacy::arm::tool::a32
