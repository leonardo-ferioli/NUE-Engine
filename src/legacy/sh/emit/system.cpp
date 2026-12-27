// `ldc`, `stc`, `lds`, `sts` of every register but FPSCR and FPUL (fpu.cpp), and the instructions that set or clear one thing. What comes after a write of SR is the driver's: it knows whether the next address is a place
// to stop at.
#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {
namespace {

// A register that these instructions move, by the field of the context; `memory`: to or from the stack that Rm or Rn points to.
struct Move { const char* field = nullptr; bool memory = false, bank = false; };

Move load_of(Op op) {
    switch (op) {
        case Op::ldc_gbr: return {"gbr", false};
        case Op::ldc_l_gbr: return {"gbr", true};
        case Op::ldc_vbr: return {"vbr", false};
        case Op::ldc_l_vbr: return {"vbr", true};
        case Op::ldc_ssr: return {"ssr", false};
        case Op::ldc_l_ssr: return {"ssr", true};
        case Op::ldc_spc: return {"spc", false};
        case Op::ldc_l_spc: return {"spc", true};
        case Op::ldc_dbr: return {"dbr", false};
        case Op::ldc_l_dbr: return {"dbr", true};
        case Op::ldc_bank: return {"bank", false, true};
        case Op::ldc_l_bank: return {"bank", true, true};
        case Op::lds_mach: return {"mach", false};
        case Op::lds_l_mach: return {"mach", true};
        case Op::lds_macl: return {"macl", false};
        case Op::lds_l_macl: return {"macl", true};
        case Op::lds_pr: return {"pr", false};
        case Op::lds_l_pr: return {"pr", true};
        default: return {};
    }
}
Move store_of(Op op) {
    switch (op) {
        case Op::stc_gbr: return {"gbr", false};
        case Op::stc_l_gbr: return {"gbr", true};
        case Op::stc_vbr: return {"vbr", false};
        case Op::stc_l_vbr: return {"vbr", true};
        case Op::stc_sgr: return {"sgr", false};
        case Op::stc_l_sgr: return {"sgr", true};
        case Op::stc_ssr: return {"ssr", false};
        case Op::stc_l_ssr: return {"ssr", true};
        case Op::stc_spc: return {"spc", false};
        case Op::stc_l_spc: return {"spc", true};
        case Op::stc_dbr: return {"dbr", false};
        case Op::stc_l_dbr: return {"dbr", true};
        case Op::stc_bank: return {"bank", false, true};
        case Op::stc_l_bank: return {"bank", true, true};
        case Op::sts_mach: return {"mach", false};
        case Op::sts_l_mach: return {"mach", true};
        case Op::sts_macl: return {"macl", false};
        case Op::sts_l_macl: return {"macl", true};
        case Op::sts_pr: return {"pr", false};
        case Op::sts_l_pr: return {"pr", true};
        default: return {};
    }
}

std::string field(const Move& how, unsigned bank) { return "ctx." + std::string(how.field) + (how.bank ? "[" + std::to_string(bank) + "]" : ""); }

}  // namespace

bool emit_system(Unit& unit, const Instruction& i) {
    const std::string n = "ctx.r[" + std::to_string(i.n) + "]", m = "ctx.r[" + std::to_string(i.m) + "]";
    // The banked registers of the table are the ones that are not active, whichever of the two banks that is; so are those of the context.
    if (const Move how = load_of(i.op); how.field) {
        if (how.memory) unit.line("%s = %s; %s += 4u;", field(how, i.n).c_str(), unit.load(m, 32).c_str(), m.c_str());
        else unit.line("%s = %s;", field(how, i.n).c_str(), m.c_str());
        return true;
    }
    if (const Move how = store_of(i.op); how.field) {
        if (how.memory) unit.line("%s; %s -= 4u;", unit.store(n + " - 4u", 32, field(how, i.m)).c_str(), n.c_str());
        else unit.line("%s = %s;", n.c_str(), field(how, i.m).c_str());
        return true;
    }
    switch (i.op) {
        case Op::ldc_sr: unit.line("SH_WRITE_SR(%s);", m.c_str()); break;
        // Rm moves before SR is written: behind it the register may be another bank's.
        case Op::ldc_l_sr: unit.line("{ const uint32_t value = %s; %s += 4u; SH_WRITE_SR(value); }", unit.load(m, 32).c_str(), m.c_str()); break;
        case Op::stc_sr: unit.line("%s = SH_READ_SR();", n.c_str()); break;
        case Op::stc_l_sr: unit.line("%s; %s -= 4u;", unit.store(n + " - 4u", 32, "SH_READ_SR()").c_str(), n.c_str()); break;
        case Op::clrt: unit.line("ctx.t = 0u;"); break;
        case Op::sett: unit.line("ctx.t = 1u;"); break;
        case Op::clrs: unit.line("ctx.s = 0u;"); break;
        case Op::sets: unit.line("ctx.s = 1u;"); break;
        case Op::clrmac: unit.line("ctx.mach = 0u; ctx.macl = 0u;"); break;
        // Loads the translation buffer, which nothing asks while the memory management unit is off.
        case Op::ldtlb: case Op::nop: break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp
