#include "recomp/emit_x87.hpp"

namespace nue::legacy::x86::tool {

bool emit_x87_function(Emitter& e) {
    const auto call = [&](const char* helper) { e.line("{}(ctx);", helper); return true; };
    switch (e.i.mnemonic()) {
    case ZYDIS_MNEMONIC_FSIN: return call("x87_fsin");
    case ZYDIS_MNEMONIC_FCOS: return call("x87_fcos");
    case ZYDIS_MNEMONIC_FSINCOS: return call("x87_fsincos");
    case ZYDIS_MNEMONIC_FPTAN: return call("x87_fptan");
    case ZYDIS_MNEMONIC_FPATAN: return call("x87_fpatan");
    case ZYDIS_MNEMONIC_F2XM1: return call("x87_f2xm1");
    case ZYDIS_MNEMONIC_FYL2X: return call("x87_fyl2x");
    case ZYDIS_MNEMONIC_FYL2XP1: return call("x87_fyl2xp1");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
