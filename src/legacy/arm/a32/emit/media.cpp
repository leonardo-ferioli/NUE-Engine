// The ARMv6: each instruction is one function of nue_legacy/arm/a32/media.h, with its shift or its turn written out before. MEDIA.md has the table. None of them reads or
// writes N, Z, C or V.
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string r(int n) { return fmt::format("c.r[{}]", n); }
std::string turned(int n, uint32_t by) { return by ? fmt::format("a32_ror({}, {})", r(n), by) : r(n); }
std::string shifted(const Writer& w, const Instr& i) {                                          // Rm by its constant, without the parentheses that an argument does not need
    std::string carry, before;
    const std::string m = w.operand(i, false, carry, before);
    return m.front() == '(' ? m.substr(1, m.size() - 2) : m;
}

bool parallel(Writer& w, const Instr& i) {
    static constexpr const char* kKinds[] = {"s", "q", "sh", "u", "uq", "uh"};
    const char* what = "";
    switch (i.op) {
        case Op::ParallelAdd16: what = "add16"; break;
        case Op::ParallelAsx: what = "asx"; break;
        case Op::ParallelSax: what = "sax"; break;
        case Op::ParallelSub16: what = "sub16"; break;
        case Op::ParallelAdd8: what = "add8"; break;
        case Op::ParallelSub8: what = "sub8"; break;
        default: return false;
    }
    const bool plain = i.parallel == Parallel::S || i.parallel == Parallel::U;                  // the others leave GE alone
    w.line("{} = a32_{}{}({}, {}{});", r(i.rd), kKinds[size_t(i.parallel)], what, r(i.rn), r(i.rm), plain ? ", c.ge" : "");
    return true;
}

bool parts(Writer& w, const Instr& i) {
    const auto extend = [&](const char* name) {
        const std::string value = fmt::format("a32_{}({})", name, turned(i.rm, i.rotate));
        const bool halves = i.op == Op::Sxtb16 || i.op == Op::Uxtb16;
        if (i.rn < 0) w.line("{} = {};", r(i.rd), value);
        else if (halves) w.line("{} = a32_add_halves({}, {});", r(i.rd), r(i.rn), value);
        else w.line("{} = {} + {};", r(i.rd), r(i.rn), value);
        return true;
    };
    const auto one = [&](const char* name) { w.line("{} = a32_{}({});", r(i.rd), name, r(i.rm)); return true; };
    const auto pack = [&](const char* name) { w.line("{} = a32_{}({}, {});", r(i.rd), name, r(i.rn), shifted(w, i)); return true; };
    const auto saturate = [&](const char* name) { w.line("{} = a32_{}({}, {}, c.q);", r(i.rd), name, shifted(w, i), i.bits); return true; };
    switch (i.op) {
        case Op::Sxtb: return extend("sxtb");
        case Op::Sxtb16: return extend("sxtb16");
        case Op::Sxth: return extend("sxth");
        case Op::Uxtb: return extend("uxtb");
        case Op::Uxtb16: return extend("uxtb16");
        case Op::Uxth: return extend("uxth");
        case Op::Rev: return one("rev");
        case Op::Rev16: return one("rev16");
        case Op::Revsh: return one("revsh");
        case Op::Pkhbt: return pack("pkhbt");
        case Op::Pkhtb: return pack("pkhtb");
        case Op::Ssat: return saturate("ssat");
        case Op::Usat: return saturate("usat");
        case Op::Ssat16: return saturate("ssat16");
        case Op::Usat16: return saturate("usat16");
        case Op::Sel: w.line("{} = a32_sel({}, {}, c.ge);", r(i.rd), r(i.rn), r(i.rm)); return true;
        default: return parallel(w, i);
    }
}

// What a 64-bit product is added to, and where it goes. The names stay in the instruction's own block (function.cpp).
void long_product(Writer& w, const Instr& i, const std::string& value) {
    w.line("const uint64_t v = {};", value);
    w.line("{} = uint32_t(v);", r(i.rd));
    w.line("{} = uint32_t(v >> 32);", r(i.rd2));
}
bool products(Writer& w, const Instr& i) {
    const std::string n = r(i.rm), m = turned(i.rs, i.x ? 16 : 0), added = i.rn >= 0 ? ", " + r(i.rn) : "";
    const auto together = [&] { return fmt::format("uint64_t({}) << 32 | {}", r(i.rd2), r(i.rd)); };
    switch (i.op) {
        case Op::Usad8: w.line("{} = {}a32_usad8({}, {});", r(i.rd), i.rn >= 0 ? r(i.rn) + " + " : "", n, m); return true;
        case Op::Smlad: w.line("{} = a32_{}({}, {}{}, c.q);", r(i.rd), i.rn >= 0 ? "smlad" : "smuad", n, m, added); return true;
        case Op::Smlsd:                                                                         // two products less one another always fit
            if (i.rn >= 0) w.line("{} = a32_smlsd({}, {}{}, c.q);", r(i.rd), n, m, added);
            else w.line("{} = a32_smusd({}, {});", r(i.rd), n, m);
            return true;
        case Op::Smmla: w.line("{} = a32_{}({}, {}{}, {});", r(i.rd), i.rn >= 0 ? "smmla" : "smmul", n, m, added, i.round ? "0x80000000u" : "0u"); return true;
        case Op::Smmls: w.line("{} = a32_smmls({}, {}{}, {});", r(i.rd), n, m, added, i.round ? "0x80000000u" : "0u"); return true;
        case Op::Smlald: long_product(w, i, fmt::format("a32_smlald({}, {}, {})", n, m, together())); return true;
        case Op::Smlsld: long_product(w, i, fmt::format("a32_smlsld({}, {}, {})", n, m, together())); return true;
        case Op::Umaal: long_product(w, i, fmt::format("a32_umaal({}, {}, {}, {})", n, m, r(i.rd), r(i.rd2))); return true;
        default: return false;
    }
}

bool exclusive(Writer& w, const Instr& i) {
    const char* suffix = "";
    uint32_t bytes = 4;
    switch (i.op) {
        case Op::Ldrex: case Op::Strex: break;
        case Op::Ldrexb: case Op::Strexb: suffix = "B"; bytes = 1; break;
        case Op::Ldrexh: case Op::Strexh: suffix = "H"; bytes = 2; break;
        case Op::Ldrexd: case Op::Strexd: suffix = "D"; bytes = 8; break;
        case Op::Clrex: w.line("A32_CLREX();"); return true;
        default: return false;
    }
    if (bytes > 1) w.line("A32_ALIGNED({}, {}, 0x{:X}u);", r(i.rn), bytes, i.pc);
    if (i.op == Op::Ldrexd) long_product(w, i, fmt::format("A32_LDREXD({})", r(i.rn)));         // two registers from 64 bits, as after a product
    else if (i.rm < 0) w.line("{} = A32_LDREX{}({});", r(i.rd), suffix, r(i.rn));
    else if (i.op == Op::Strexd) w.line("{} = A32_STREXD({}, uint64_t({}) << 32 | {});", r(i.rd), r(i.rn), r(i.rm + 1), r(i.rm));
    else w.line("{} = A32_STREX{}({}, {});", r(i.rd), suffix, r(i.rn), r(i.rm));
    return true;
}

// Where the two words of srs and rfe begin, from the base register: the lower address has r14 or pc.
int32_t first_word(const Instr& i) { return i.add ? (i.pre ? 4 : 0) : i.pre ? -8 : -4; }

bool processor(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Cps: {
            const uint32_t masks = (i.fields & 1 ? 0x40u : 0u) | (i.fields & 2 ? 0x80u : 0u);  // F and I. A masks aborts that come late, and here none do
            const uint32_t clear = masks | (i.has_imm ? 0x1Fu : 0u), set = (i.op1 == 3 ? masks : 0u) | (i.has_imm ? i.imm : 0u);
            if (!clear) return true;
            w.line("A32_CPS(0x{:X}u, 0x{:X}u);", clear, set);
            // An interrupt that waited may be due now, as after msr. When every place that the guest can leave from has to be an entry of the table, this one is not among
            // them (passes/plan.cpp), and the next safe point delivers it.
            if (w.unit.options.landings != Landings::All) w.line("A32_POLL(0, {});", w.place(i.end() | uint32_t(i.thumb)));
            return true;
        }
        case Op::Srs: w.line("A32_SRS(0x{:X}u, {}, {});", i.imm, first_word(i), !i.writeback ? 0 : i.add ? 8 : -8); return true;
        case Op::Rfe: {
            const int32_t at = first_word(i);
            w.line("const uint32_t a = {}{};", r(i.rn), at < 0 ? fmt::format(" - {}u", -at) : at ? fmt::format(" + {}u", at) : "");
            if (i.writeback) w.line("{} = {} {} 8u;", r(i.rn), r(i.rn), i.add ? "+" : "-");     // of the mode that ends here
            w.line("A32_RFE(a);");
            return true;
        }
        case Op::Setend:                                                                        // little-endian it is already. The decoder lets nothing else through
            if (i.imm) w.unimplemented(i);
            return true;
        case Op::Yield: case Op::Wfe: case Op::Wfi: w.line("A32_WAIT();"); return true;
        case Op::Sev: return true;                                                              // who waits in wfe looks again after the next safe point anyway
        default: return false;
    }
}

}  // namespace

bool emit_media(Writer& w, const Instr& i) { return parts(w, i) || products(w, i) || exclusive(w, i) || processor(w, i); }

}  // namespace nue::legacy::arm::tool::a32
