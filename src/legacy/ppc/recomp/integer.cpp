// Integer arithmetic and logic. Owner: package ppc-integer. Ported from the printers of src/legacy/x360/recomp/recompiler.cpp (docs/THIRD_PARTY_PPC.md), which know
// the 32-bit mode only.
//
// A general register has 64 bits in the context on every processor. On the 750 family what is above the low word has no meaning: an operation may leave anything
// there, so the same `.u64` text serves both, and whatever looks at a whole register (record forms, carries, overflow) looks at the part that the mode has.
// Additions are done on unsigned numbers, because the guest's wrap round and a C++ compiler may assume that signed ones do not.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

bool sets_overflow(const Insn& i) { return (info(i.op).modifiers & kOe) && i.overflow(); }
void record(Emitter& e, uint32_t n) { if ((info(e.i.op).modifiers & kRc) && e.i.record()) e.record(n); }        // bit 31 of a D form belongs to its immediate

// OV says what this instruction did, SO that one did it since somebody last cleared it.
void overflow(Emitter& e, const std::string& condition) { e.line("{0}.ov = {1}; {0}.so |= {0}.ov;", e.xer(), condition); }

// ---- sums: every one is x + y + c in the width of the mode, since a subtraction adds the complement and 1. The carry is the bit above the sum, and it overflows
// when x and y have one sign and the sum has the other.
void sum(Emitter& e, const std::string& x, const std::string& y, const std::string& c, bool carries) {
    const bool wide = e.cpu.mode64;
    const char* type = wide ? "uint64_t" : "uint32_t";
    const int bits = wide ? 64 : 32;
    e.line("{{ const {} x = {}, y = {};", type, x, y);
    e.line("const {} sum = {} + y{};", wide ? "unsigned __int128" : "uint64_t", wide ? "(unsigned __int128)x" : "uint64_t(x)", c);
    e.line("{}.u64 = {}(sum);", e.r(e.i.rd()), type);
    if (carries) e.line("{}.ca = uint8_t(sum >> {});", e.xer(), bits);
    if (sets_overflow(e.i)) overflow(e, fmt::format("uint8_t(((x ^ {0}(sum)) & (y ^ {0}(sum))) >> {1})", type, bits - 1));
    e.line("}}");
}

bool emit_sum(Emitter& e) {
    const Insn& i = e.i;
    // Called for every instruction there is: the texts are made when a case wants them.
    const auto d = [&] { return e.r(i.rd()); };
    const auto a = [&] { return e.r(i.ra()); };
    const auto b = [&] { return e.r(i.rb()); };
    const auto x = [&] { return a() + "." + e.full_unsigned(); };
    const auto not_x = [&] { return "~" + x(); };
    const auto y = [&] { return b() + "." + e.full_unsigned(); };
    const auto ones = [&] { return std::string(e.cpu.mode64 ? "~uint64_t(0)" : "~uint32_t(0)"); };
    const auto ca = [&] { return " + " + e.xer() + ".ca"; };
    const auto immediate = [&] { return fmt::format("{}({})", e.cpu.mode64 ? "uint64_t" : "uint32_t", e.immediate()); };
    switch (i.op) {
        case Op::addi:
            if (i.ra() == 0) e.line("{}.s64 = {};", d(), e.immediate());
            else e.line("{}.u64 = {}.u64 + {};", d(), a(), e.immediate());
            return true;
        case Op::addis: {
            const bool known = !e.unit.immediates.contains(i.address);
            const std::string high = known ? fmt::format("{}", int64_t(i.simm()) * 65536) : fmt::format("int32_t({}) * 65536", e.immediate());
            if (i.ra() == 0) e.line("{}.s64 = {};", d(), high);
            else e.line("{}.u64 = {}.u64 + {};", d(), a(), high);
            return true;
        }
        case Op::add:
            if (sets_overflow(i)) sum(e, x(), y(), "", false);
            else e.line("{}.u64 = {}.u64 + {}.u64;", d(), a(), b());
            break;
        case Op::subf:
            if (sets_overflow(i)) sum(e, not_x(), y(), " + 1", false);
            else e.line("{}.u64 = {}.u64 - {}.u64;", d(), b(), a());
            break;
        case Op::neg:
            if (sets_overflow(i)) sum(e, not_x(), "0", " + 1", false);
            else e.line("{}.u64 = 0 - {}.u64;", d(), a());
            break;
        case Op::addc: sum(e, x(), y(), "", true); break;
        case Op::adde: sum(e, x(), y(), ca(), true); break;
        case Op::addme: sum(e, x(), ones(), ca(), true); break;
        case Op::addze: sum(e, x(), "0", ca(), true); break;
        case Op::subfc: sum(e, not_x(), y(), " + 1", true); break;
        case Op::subfe:
            if (i.ra() == i.rb()) {                                     // the compilers' CA - 1: whatever is in the register, CA stays as it is
                e.line("{}.s64 = int64_t({}.ca) - 1;", d(), e.xer());
                if (sets_overflow(i)) overflow(e, "0");
            } else sum(e, not_x(), y(), ca(), true);
            break;
        case Op::subfme: sum(e, not_x(), ones(), ca(), true); break;
        case Op::subfze: sum(e, not_x(), "0", ca(), true); break;
        case Op::addic: sum(e, x(), immediate(), "", true); return true;
        case Op::addic_rc: sum(e, x(), immediate(), "", true); e.record(i.rd()); return true;
        case Op::subfic: sum(e, not_x(), immediate(), " + 1", true); return true;
        default: return false;
    }
    record(e, i.rd());
    return true;
}

// ---- multiply, divide
// A divide that has no result does not trap on these processors, as it would on the host. The 750 family then gives -1 for a negative dividend and 0 for another one
// (measured by the authors of Dolphin and decaf-emu). The architecture leaves the Cell's result open: 0 here, and 0 above a 32-bit quotient, as RPCS3 has it.
void divide(Emitter& e, int bits, bool is_signed) {
    const std::string d = e.r(e.i.rd()), a = e.r(e.i.ra()), b = e.r(e.i.rb());
    if (is_signed) {
        e.line("{{ const int{0}_t x = {1}.s{0}, y = {2}.s{0}; const bool none = y == 0 || (x == INT{0}_MIN && y == -1);", bits, a, b);
        if (!e.cpu.mode64) e.line("{}.s64 = none ? x >> 31 : x / y;", d);
        else e.line("{}.u64 = none ? 0 : uint{}_t(x / y);", d, bits);
    } else {
        e.line("{{ const uint{0}_t x = {1}.u{0}, y = {2}.u{0}; const bool none = y == 0;", bits, a, b);
        e.line("{}.u64 = none ? 0 : x / y;", d);
    }
    if (sets_overflow(e.i)) overflow(e, "none");
    e.line("}}");
}

bool emit_product(Emitter& e) {
    const Insn& i = e.i;
    const auto d = [&] { return e.r(i.rd()); };
    const auto a = [&] { return e.r(i.ra()); };
    const auto b = [&] { return e.r(i.rb()); };
    switch (i.op) {
        case Op::mulli: e.line("{}.u64 = {}.u64 * uint64_t({});", d(), a(), e.immediate()); return true;
        case Op::mullw:                                                 // the Cell keeps all 64 bits of the product, and its record form looks at them
            if (sets_overflow(i)) {
                e.line("{{ const int64_t product = int64_t({}.s32) * {}.s32;", a(), b());
                e.line("{}.s64 = product;", d());
                overflow(e, "product != int32_t(product)");
                e.line("}}");
            } else e.line("{}.s64 = int64_t({}.s32) * {}.s32;", d(), a(), b());
            break;
        case Op::mulld:
            if (sets_overflow(i)) {
                e.line("{{ int64_t product;");
                overflow(e, fmt::format("__builtin_mul_overflow({}.s64, {}.s64, &product)", a(), b()));
                e.line("{}.s64 = product; }}", d());
            } else e.line("{}.u64 = {}.u64 * {}.u64;", d(), a(), b());
            break;
        case Op::mulhw: e.line("{}.s64 = int64_t({}.s32) * {}.s32 >> 32;", d(), a(), b()); break;
        case Op::mulhwu: e.line("{}.u64 = uint64_t({}.u32) * {}.u32 >> 32;", d(), a(), b()); break;
        case Op::mulhd: e.line("{}.s64 = int64_t((__int128){}.s64 * {}.s64 >> 64);", d(), a(), b()); break;
        case Op::mulhdu: e.line("{}.u64 = uint64_t((unsigned __int128){}.u64 * {}.u64 >> 64);", d(), a(), b()); break;
        case Op::divw: divide(e, 32, true); break;
        case Op::divwu: divide(e, 32, false); break;
        case Op::divd: divide(e, 64, true); break;
        case Op::divdu: divide(e, 64, false); break;
        default: return false;
    }
    record(e, i.rd());
    return true;
}

// ---- logic: the result goes to rA
void combine(Emitter& e, const char* op, bool not_right = false, bool not_result = false) {
    const std::string value = fmt::format("{}.u64 {} {}{}.u64", e.r(e.i.rd()), op, not_right ? "~" : "", e.r(e.i.rb()));
    if (not_result) e.line("{}.u64 = ~({});", e.r(e.i.ra()), value);
    else e.line("{}.u64 = {};", e.r(e.i.ra()), value);
}
void copy(Emitter& e) { if (e.i.ra() != e.i.rd()) e.line("{}.u64 = {}.u64;", e.r(e.i.ra()), e.r(e.i.rd())); }

// The low or the high 16 bits, the rest 0. Without a relocation a constant.
void combine_immediate(Emitter& e, const char* op, bool high) {
    const Insn& i = e.i;
    const bool known = !e.unit.immediates.contains(i.address);
    if (known && i.uimm() == 0 && *op != '&') return copy(e);           // `ori 0, 0, 0` is the nop
    const std::string value = known ? fmt::format("0x{:X}", high ? i.uimm() << 16 : i.uimm())
        : high ? fmt::format("(uint32_t(uint16_t({})) << 16)", e.immediate()) : fmt::format("uint16_t({})", e.immediate());
    e.line("{}.u64 = {}.u64 {} {};", e.r(i.ra()), e.r(i.rd()), op, value);
}

bool emit_logic(Emitter& e) {
    const Insn& i = e.i;
    const bool same = i.rd() == i.rb();
    switch (i.op) {
        case Op::and_: same ? copy(e) : combine(e, "&"); break;
        case Op::or_: same ? copy(e) : combine(e, "|"); break;          // mr; with one register three times a hint about the thread's priority
        case Op::xor_: if (same) e.line("{}.u64 = 0;", e.r(i.ra())); else combine(e, "^"); break;
        case Op::nor: if (same) e.line("{}.u64 = ~{}.u64;", e.r(i.ra()), e.r(i.rd())); else combine(e, "|", false, true); break;
        case Op::nand: combine(e, "&", false, true); break;
        case Op::eqv: combine(e, "^", false, true); break;
        case Op::andc: combine(e, "&", true); break;
        case Op::orc: combine(e, "|", true); break;
        case Op::extsb: e.line("{}.s64 = {}.s8;", e.r(i.ra()), e.r(i.rd())); break;
        case Op::extsh: e.line("{}.s64 = {}.s16;", e.r(i.ra()), e.r(i.rd())); break;
        case Op::extsw: e.line("{}.s64 = {}.s32;", e.r(i.ra()), e.r(i.rd())); break;
        case Op::cntlzw: e.line("{0}.u64 = {1}.u32 == 0 ? 32 : __builtin_clz({1}.u32);", e.r(i.ra()), e.r(i.rd())); break;
        case Op::cntlzd: e.line("{0}.u64 = {1}.u64 == 0 ? 64 : __builtin_clzll({1}.u64);", e.r(i.ra()), e.r(i.rd())); break;
        case Op::andi_rc: combine_immediate(e, "&", false); e.record(i.ra()); return true;
        case Op::andis_rc: combine_immediate(e, "&", true); e.record(i.ra()); return true;
        case Op::ori: combine_immediate(e, "|", false); return true;
        case Op::oris: combine_immediate(e, "|", true); return true;
        case Op::xori: combine_immediate(e, "^", false); return true;
        case Op::xoris: combine_immediate(e, "^", true); return true;
        default: return false;
    }
    record(e, i.ra());
    return true;
}
}  // namespace

bool emit_integer(Emitter& e) { return emit_sum(e) || emit_product(e) || emit_logic(e); }

}  // namespace nue::legacy::ppc::tool
