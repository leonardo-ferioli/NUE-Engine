// The PSP's additions for whole numbers. Several have other encodings than in MIPS32: clz, clo, madd and its family sit in SPECIAL, max and min exist only here, rotr is srl with bit 21 set and rotrv is srlv with bit 6
// set. srl and srlv themselves are in integer.cpp. What each gives: ops/allegrex.hpp.
//
// Not translated: halt, mfic and mtic (the decoder calls them sleep, mfie and mtie). They stop the processor and mask interrupts, only the kernel may run them, and programs reach them through imported functions.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

bool emit_allegrex(Unit& u, const Instruction& i) {
    if (u.profile != Profile::allegrex) return false;
    const unsigned rs = i.rs(), rt = i.rt(), rd = i.rd(), sa = i.sa();
    const std::string s = u.read32(rs), t = u.read32(rt);
    const auto one = [&](const char* name, const std::string& a) { u.write32(rd, std::string("ops::allegrex::") + name + "(" + a + ")"); return true; };
    const auto two = [&](const char* name) { u.write32(rd, std::string("ops::allegrex::") + name + "(" + s + ", " + t + ")"); return true; };
    const auto product = [&](const char* name) { u.line("ops::allegrex::%s(ctx.hi, ctx.lo, %s, %s);", name, s.c_str(), t.c_str()); return true; };
    switch (i.id) {
    case RABBITIZER_INSTR_ID_r4000allegrex_ext:                                                             // rd holds size - 1
        u.write32(rt, "ops::allegrex::ext(" + s + ", " + std::to_string(sa) + ", " + std::to_string(rd + 1) + ")");
        return true;
    case RABBITIZER_INSTR_ID_r4000allegrex_ins:                                                             // rd holds the last bit
        u.write32(rt, "ops::allegrex::ins(" + t + ", " + s + ", " + std::to_string(sa) + ", " + std::to_string(rd) + ")");
        return true;
    case RABBITIZER_INSTR_ID_r4000allegrex_rotr: u.write32(rd, "ops::allegrex::rotr(" + t + ", " + std::to_string(sa) + ")"); return true;
    case RABBITIZER_INSTR_ID_r4000allegrex_rotrv: u.write32(rd, "ops::allegrex::rotr(" + t + ", " + s + ")"); return true;
    case RABBITIZER_INSTR_ID_r4000allegrex_seb: return one("seb", t);
    case RABBITIZER_INSTR_ID_r4000allegrex_seh: return one("seh", t);
    case RABBITIZER_INSTR_ID_r4000allegrex_wsbh: return one("wsbh", t);
    case RABBITIZER_INSTR_ID_r4000allegrex_wsbw: return one("wsbw", t);
    case RABBITIZER_INSTR_ID_r4000allegrex_bitrev: return one("bitrev", t);
    case RABBITIZER_INSTR_ID_r4000allegrex_clz: return one("clz", s);
    case RABBITIZER_INSTR_ID_r4000allegrex_clo: return one("clo", s);
    case RABBITIZER_INSTR_ID_r4000allegrex_max: return two("max");
    case RABBITIZER_INSTR_ID_r4000allegrex_min: return two("min");
    case RABBITIZER_INSTR_ID_r4000allegrex_madd: return product("madd");
    case RABBITIZER_INSTR_ID_r4000allegrex_maddu: return product("maddu");
    case RABBITIZER_INSTR_ID_r4000allegrex_msub: return product("msub");
    case RABBITIZER_INSTR_ID_r4000allegrex_msubu: return product("msubu");
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
