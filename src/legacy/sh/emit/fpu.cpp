// Floating point of the SH-4: moves, arithmetic, comparisons, conversions, FPSCR and FPUL. fipr, ftrv, fsca and fsrra are in vector.cpp.
//
// The same word is a single or a double operation by FPSCR.PR, and a move of one register or of two by FPSCR.SZ. Where the analysis knows the bit (Unit::modes) the text has the one form, behind a word that can check it
// (SH_SINGLE, SH_DOUBLE, SH_ONE, SH_PAIR: ops/fpu.hpp); elsewhere it asks when it runs.
#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {
namespace {

std::string reg(unsigned n) { return "ctx.r[" + std::to_string(n) + "]"; }
std::string single(unsigned n) { return "ctx.fr[" + std::to_string(n) + "]"; }

// What depends on PR: ops::fpu::<name>, which asks, or its form for singles (_s) or doubles (_d).
void by_pr(Unit& unit, const Instruction& i, const char* name, const std::string& operands) {
    switch (unit.modes(i).pr) {
        case Mode::clear: unit.line("SH_SINGLE(0x%08X) ops::fpu::%s_s(ctx, %s);", unsigned(i.address), name, operands.c_str()); break;
        case Mode::set: unit.line("SH_DOUBLE(0x%08X) ops::fpu::%s_d(ctx, %s);", unsigned(i.address), name, operands.c_str()); break;
        case Mode::unknown: unit.line("ops::fpu::%s(ctx, %s);", name, operands.c_str()); break;
    }
}
void two(Unit& unit, const Instruction& i, const char* name) { by_pr(unit, i, name, std::to_string(i.n) + ", " + std::to_string(i.m)); }

// The seven forms of `fmov`.
struct Move {
    enum Where : uint8_t { none, registers, at, with_r0, increment, decrement } where = none;
    bool store = false;
};
Move move_of(Op op) {
    switch (op) {
        case Op::fmov_reg: return {Move::registers, false};
        case Op::fmov_load: return {Move::at, false};
        case Op::fmov_store: return {Move::at, true};
        case Op::fmov_load_inc: return {Move::increment, false};
        case Op::fmov_store_dec: return {Move::decrement, true};
        case Op::fmov_load_r0: return {Move::with_r0, false};
        case Op::fmov_store_r0: return {Move::with_r0, true};
        default: return {};
    }
}

// For one size: the statements of the move. The field of a pair goes into the text as it is: its bit 0 is the bank.
std::string move_text(const Unit& unit, const Instruction& i, const Move& how, bool pair) {
    if (how.where == Move::registers) return pair ? "ops::fpu::move_pair(ctx, " + std::to_string(i.n) + ", " + std::to_string(i.m) + ");" : single(i.n) + " = " + single(i.m) + ";";
    const std::string pointer = reg(how.store ? i.n : i.m), bytes = pair ? "8u" : "4u";
    const unsigned data = how.store ? i.m : i.n;
    std::string address = pointer;
    if (how.where == Move::with_r0) address = "ctx.r[0] + " + pointer;
    if (how.where == Move::decrement) address = pointer + " - " + bytes;

    std::string out;
    if (pair) out = std::string(unit.function.inner ? "SH_INNER_" : "SH_") + (how.store ? "STORE_PAIR(" : "LOAD_PAIR(") + address + ", " + std::to_string(data) + ");";
    else if (how.store) out = unit.store(address, 32, single(data)) + ";";
    else out = single(data) + " = " + unit.load(address, 32) + ";";
    if (how.where == Move::increment) out += " " + pointer + " += " + bytes + ";";
    if (how.where == Move::decrement) out += " " + pointer + " -= " + bytes + ";";
    return out;
}

void move(Unit& unit, const Instruction& i, const Move& how) {
    switch (unit.modes(i).sz) {
        case Mode::clear: unit.line("SH_ONE(0x%08X) %s", unsigned(i.address), move_text(unit, i, how, false).c_str()); break;
        case Mode::set: unit.line("SH_PAIR(0x%08X) %s", unsigned(i.address), move_text(unit, i, how, true).c_str()); break;
        case Mode::unknown: unit.line("if (ctx.fpscr & kFpscrSz) { %s } else { %s }", move_text(unit, i, how, true).c_str(), move_text(unit, i, how, false).c_str()); break;
    }
}

}  // namespace

bool emit_fpu(Unit& unit, const Instruction& i) {
    if (const Move how = move_of(i.op); how.where != Move::none) { move(unit, i, how); return true; }
    const std::string n = reg(i.n), m = reg(i.m);
    switch (i.op) {
        // ---- constants, FPUL as a way between the registers, the sign: bits, the same in every mode
        case Op::fldi0: unit.line("%s = 0u;", single(i.n).c_str()); break;
        case Op::fldi1: unit.line("%s = 0x3F800000u;", single(i.n).c_str()); break;
        case Op::flds: unit.line("ctx.fpul = %s;", single(i.m).c_str()); break;
        case Op::fsts: unit.line("%s = ctx.fpul;", single(i.n).c_str()); break;
        case Op::fabs: unit.line("ops::fpu::fabs(ctx, %u);", unsigned(i.n)); break;
        case Op::fneg: unit.line("ops::fpu::fneg(ctx, %u);", unsigned(i.n)); break;

        // ---- arithmetic
        case Op::fadd: two(unit, i, "fadd"); break;
        case Op::fsub: two(unit, i, "fsub"); break;
        case Op::fmul: two(unit, i, "fmul"); break;
        case Op::fdiv: two(unit, i, "fdiv"); break;
        case Op::fsqrt: by_pr(unit, i, "fsqrt", std::to_string(i.n)); break;
        case Op::fmac: unit.line("ops::fpu::fmac(ctx, %u, %u);", unsigned(i.n), unsigned(i.m)); break;
        case Op::fcmp_eq: two(unit, i, "fcmp_eq"); break;
        case Op::fcmp_gt: two(unit, i, "fcmp_gt"); break;

        // ---- conversions. The field of fcnvds and fcnvsd is the number of the pair
        case Op::float_: by_pr(unit, i, "float_fpul", std::to_string(i.n)); break;
        case Op::ftrc: by_pr(unit, i, "ftrc", std::to_string(i.m)); break;
        case Op::fcnvds: unit.line("ops::fpu::fcnvds(ctx, %u);", 2u * i.m); break;
        case Op::fcnvsd: unit.line("ops::fpu::fcnvsd(ctx, %u);", 2u * i.n); break;

        // ---- FPSCR: the other bank and the host's rounding follow it
        case Op::lds_fpscr: unit.line("SH_WRITE_FPSCR(%s);", m.c_str()); break;
        case Op::lds_l_fpscr: unit.line("{ const uint32_t value = %s; %s += 4u; SH_WRITE_FPSCR(value); }", unit.load(m, 32).c_str(), m.c_str()); break;
        case Op::sts_fpscr: unit.line("%s = ctx.fpscr;", n.c_str()); break;
        case Op::sts_l_fpscr: unit.line("%s; %s -= 4u;", unit.store(n + " - 4u", 32, "ctx.fpscr").c_str(), n.c_str()); break;
        case Op::frchg: unit.line("SH_WRITE_FPSCR(ctx.fpscr ^ kFpscrFr);"); break;
        case Op::fschg: unit.line("ctx.fpscr ^= kFpscrSz;"); break;

        // ---- FPUL
        case Op::lds_fpul: unit.line("ctx.fpul = %s;", m.c_str()); break;
        case Op::lds_l_fpul: unit.line("ctx.fpul = %s; %s += 4u;", unit.load(m, 32).c_str(), m.c_str()); break;
        case Op::sts_fpul: unit.line("%s = ctx.fpul;", n.c_str()); break;
        case Op::sts_l_fpul: unit.line("%s; %s -= 4u;", unit.store(n + " - 4u", 32, "ctx.fpul").c_str(), n.c_str()); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp
