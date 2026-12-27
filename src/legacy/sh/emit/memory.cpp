// Loads and stores of the general registers, literals, `mova`, the forms with GBR, `tas.b`, the two products that read their operands from memory, `movca.l`, cache instructions.
#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {
namespace {

std::string reg(unsigned n) { return "ctx.r[" + std::to_string(n) + "]"; }
std::string plus(const std::string& base, uint32_t offset) { return offset ? base + " + " + std::to_string(offset) + "u" : base; }

// How an instruction of this group moves a general register: which way, how wide, and where. Rows of the table that differ in nothing else are one here.
struct Move {
    enum Where : uint8_t { none, at, with_displacement, with_r0, with_gbr, increment, decrement } where = none;
    unsigned bits = 0;
    bool store = false;
};
Move move_of(Op op) {
    switch (op) {
        case Op::mov_b_load: return {Move::at, 8, false};
        case Op::mov_w_load: return {Move::at, 16, false};
        case Op::mov_l_load: return {Move::at, 32, false};
        case Op::mov_b_store: return {Move::at, 8, true};
        case Op::mov_w_store: return {Move::at, 16, true};
        case Op::mov_l_store: return {Move::at, 32, true};
        case Op::mov_b_load_inc: return {Move::increment, 8, false};
        case Op::mov_w_load_inc: return {Move::increment, 16, false};
        case Op::mov_l_load_inc: return {Move::increment, 32, false};
        case Op::mov_b_store_dec: return {Move::decrement, 8, true};
        case Op::mov_w_store_dec: return {Move::decrement, 16, true};
        case Op::mov_l_store_dec: return {Move::decrement, 32, true};
        case Op::mov_b_load_disp: return {Move::with_displacement, 8, false};
        case Op::mov_w_load_disp: return {Move::with_displacement, 16, false};
        case Op::mov_l_load_disp: return {Move::with_displacement, 32, false};
        case Op::mov_b_store_disp: return {Move::with_displacement, 8, true};
        case Op::mov_w_store_disp: return {Move::with_displacement, 16, true};
        case Op::mov_l_store_disp: return {Move::with_displacement, 32, true};
        case Op::mov_b_load_r0: return {Move::with_r0, 8, false};
        case Op::mov_w_load_r0: return {Move::with_r0, 16, false};
        case Op::mov_l_load_r0: return {Move::with_r0, 32, false};
        case Op::mov_b_store_r0: return {Move::with_r0, 8, true};
        case Op::mov_w_store_r0: return {Move::with_r0, 16, true};
        case Op::mov_l_store_r0: return {Move::with_r0, 32, true};
        case Op::mov_b_load_gbr: return {Move::with_gbr, 8, false};
        case Op::mov_w_load_gbr: return {Move::with_gbr, 16, false};
        case Op::mov_l_load_gbr: return {Move::with_gbr, 32, false};
        case Op::mov_b_store_gbr: return {Move::with_gbr, 8, true};
        case Op::mov_w_store_gbr: return {Move::with_gbr, 16, true};
        case Op::mov_l_store_gbr: return {Move::with_gbr, 32, true};
        default: return {};
    }
}
// The rows whose data register is r0 because the word has no room for another one.
bool only_r0(Op op, Move::Where where) {
    return where == Move::with_gbr || op == Op::mov_b_load_disp || op == Op::mov_w_load_disp || op == Op::mov_b_store_disp || op == Op::mov_w_store_disp;
}

void move(Unit& unit, const Instruction& i, const Move& how) {
    const unsigned data = only_r0(i.op, how.where) ? 0 : how.store ? i.m : i.n;
    const std::string base = reg(how.store ? i.n : i.m);
    const unsigned bytes = how.bits / 8;
    std::string address = base;
    if (how.where == Move::with_displacement) address = plus(base, i.displacement());
    else if (how.where == Move::with_r0) address = "ctx.r[0] + " + base;
    else if (how.where == Move::with_gbr) address = plus("ctx.gbr", i.displacement());
    else if (how.where == Move::decrement) address = base + " - " + std::to_string(bytes) + "u";

    if (how.store) {
        const std::string text = unit.store(address, how.bits, reg(data));
        if (how.where == Move::decrement) unit.line("%s; %s -= %uu;", text.c_str(), base.c_str(), bytes);
        else unit.line("%s;", text.c_str());
        return;
    }
    // There is no load without a sign: compilers write extu.b behind it.
    std::string value = unit.load(address, how.bits);
    if (how.bits != 32) value = "uint32_t(int32_t(int" + std::to_string(how.bits) + "_t(" + value + ")))";
    if (how.where == Move::increment && i.n != i.m) unit.line("%s = %s; %s += %uu;", reg(data).c_str(), value.c_str(), base.c_str(), bytes);
    else unit.line("%s = %s;", reg(data).c_str(), value.c_str());
}

// `and.b #imm,@(R0,GBR)` and the two like it.
void change_byte(Unit& unit, const Instruction& i, char how) {
    unit.line("{ const uint32_t address = ctx.r[0] + ctx.gbr; %s; }", unit.store("address", 8, unit.load("address", 8) + " " + how + " " + std::to_string(i.uimm()) + "u").c_str());
}

// The operand at Rn is read first. With n = m the register moves twice, and two words that follow each other are multiplied.
void multiply_and_add(Unit& unit, const Instruction& i, unsigned bits, const char* function) {
    const std::string n = reg(i.n), m = reg(i.m);
    unit.line("{ const uint%u_t first = %s; %s += %uu; const uint%u_t second = %s; %s += %uu; ops::integer::%s(ctx, first, second); }", bits, unit.load(n, bits).c_str(), n.c_str(), bits / 8, bits,
              unit.load(m, bits).c_str(), m.c_str(), bits / 8, function);
}

}  // namespace

bool emit_memory(Unit& unit, const Instruction& i) {
    if (const Move how = move_of(i.op); how.where != Move::none) { move(unit, i, how); return true; }
    const std::string n = reg(i.n);
    switch (i.op) {
        case Op::mov_w_pc: case Op::mov_l_pc: unit.line("%s = %s;", n.c_str(), unit.literal(i, unit.slot_pc).c_str()); break;
        case Op::mova: unit.line("ctx.r[0] = %s;", unit.pc_address(i).c_str()); break;
        case Op::mac_w: multiply_and_add(unit, i, 16, "mac_w"); break;
        case Op::mac_l: multiply_and_add(unit, i, 32, "mac_l"); break;
        case Op::and_b_gbr: change_byte(unit, i, '&'); break;
        case Op::or_b_gbr: change_byte(unit, i, '|'); break;
        case Op::xor_b_gbr: change_byte(unit, i, '^'); break;
        case Op::tst_b_gbr: unit.line("ctx.t = (%s & %uu) == 0u;", unit.load("ctx.r[0] + ctx.gbr", 8).c_str(), i.uimm()); break;
        case Op::tas_b:
            if (!unit.function.inner) unit.line("ctx.t = SH_TAS(%s);", n.c_str());
            else unit.line("{ const uint32_t address = %s; const uint8_t before = %s; %s; ctx.t = before == 0u; }", n.c_str(), unit.load("address", 8).c_str(), unit.store("address", 8, "before | 0x80u").c_str());
            break;
        // It takes the line in the cache without reading it from memory, which nobody can tell from a store.
        case Op::movca_l: unit.line("%s;", unit.store(n, 32, "ctx.r[0]").c_str()); break;
        case Op::ocbi: unit.line("SH_CACHE(%s, invalidate);", n.c_str()); break;
        case Op::ocbp: unit.line("SH_CACHE(%s, purge);", n.c_str()); break;
        case Op::ocbwb: unit.line("SH_CACHE(%s, write_back);", n.c_str()); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp
