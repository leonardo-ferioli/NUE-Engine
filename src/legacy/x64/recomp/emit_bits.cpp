// nue_x64_recomp, family "bits": shl shr sar rol ror rcl rcr shld shrd bt bts btr btc bsf bsr popcnt lzcnt tzcnt andn bextr blsi blsmsk blsr crc32.
// Helpers: include/nue_legacy/x64/x64_bits.h. What is covered and where it differs from the processor: notes/bits.md.
//
// bts, btr and btc with the lock prefix answer false: they are the atomic family's. bswap and movbe are the integer family's.
#include "families.h"

namespace nue::x64recomp {
namespace {

// dst = helper(dst, count). The count is cl or a byte; the short form that has none decodes with an operand of 1. The write is there also for a count of 0: it
// clears the upper half of a 32-bit register.
bool shift(Emit& e, const char* helper) {
    e.write(0, e.format("%s<%s>(c, %s, %s, 0x%x)", helper, Emit::type(e.bits(0)), e.read(0).c_str(), e.read(1, 8).c_str(), e.live()));
    return true;
}
bool emit_shl(Emit& e) { return shift(e, "x64_shl"); }
bool emit_shr(Emit& e) { return shift(e, "x64_shr"); }
bool emit_sar(Emit& e) { return shift(e, "x64_sar"); }
bool emit_rol(Emit& e) { return shift(e, "x64_rol"); }
bool emit_ror(Emit& e) { return shift(e, "x64_ror"); }
bool emit_rcl(Emit& e) { return shift(e, "x64_rcl"); }
bool emit_rcr(Emit& e) { return shift(e, "x64_rcr"); }

bool double_shift(Emit& e, const char* helper) {
    e.write(0, e.format("%s<%s>(c, %s, %s, %s, 0x%x)", helper, Emit::type(e.bits(0)), e.read(0).c_str(), e.read(1).c_str(), e.read(2, 8).c_str(), e.live()));
    return true;
}
bool emit_shld(Emit& e) { return double_shift(e, "x64_shld"); }
bool emit_shrd(Emit& e) { return double_shift(e, "x64_shrd"); }

// Memory and an offset in a register: the operand that holds the bit can be far from the one the instruction names. It is found from the effective address, so
// a 32-bit address wraps after the offset is added, and the segment comes last.
std::string bit_address(const Emit& e) {
    std::string at = e.format("x64_bit_address<%s>(%s, %s)", Emit::type(e.bits(0)), e.address(0, false).c_str(), e.read(1).c_str());
    if (e.in.info.address_width == 32) at = "uint64_t(uint32_t(" + at + "))";
    const ZydisRegister segment = e.operand(0).mem.segment;
    if (segment == ZYDIS_REGISTER_FS) at = "c.fs_base + " + at;
    if (segment == ZYDIS_REGISTER_GS) at = "c.gs_base + " + at;
    return at;
}

bool bit_test(Emit& e, const char* helper, bool writes) {
    if (e.locked()) return false;
    const char* t = Emit::type(e.bits(0));
    if (e.is_memory(0) && e.is_register(1)) {
        e.line("{ const uint64_t at = %s; const %s a = X64_LOAD(%s, at);", bit_address(e).c_str(), t, t);
        const std::string result = e.format("%s<%s>(c, a, %s, 0x%x)", helper, t, e.read(1).c_str(), e.live());
        if (writes) e.line("X64_STORE(%s, at, %s); }", t, result.c_str());
        else e.line("%s; }", result.c_str());
        return true;
    }
    const std::string result = e.format("%s<%s>(c, %s, %s, 0x%x)", helper, t, e.read(0).c_str(), e.read(1, e.bits(0)).c_str(), e.live());
    if (writes) e.write(0, result);
    else e.line("%s;", result.c_str());
    return true;
}
bool emit_bt(Emit& e) { return bit_test(e, "x64_bt", false); }
bool emit_bts(Emit& e) { return bit_test(e, "x64_bts", true); }
bool emit_btr(Emit& e) { return bit_test(e, "x64_btr", true); }
bool emit_btc(Emit& e) { return bit_test(e, "x64_btc", true); }

bool scan(Emit& e, const char* helper) {               // no bit set: the destination is not written, not even its upper half
    const char* t = Emit::type(e.bits(0));
    e.line("{ %s index; if (%s<%s>(c, %s, index, 0x%x)) {", t, helper, t, e.read(1).c_str(), e.live());
    e.write(0, "index");
    e.line("} }");
    return true;
}
bool emit_bsf(Emit& e) { return scan(e, "x64_bsf"); }
bool emit_bsr(Emit& e) { return scan(e, "x64_bsr"); }

bool from_one(Emit& e, const char* helper) {           // dst = helper(src)
    e.write(0, e.format("%s<%s>(c, %s, 0x%x)", helper, Emit::type(e.bits(0)), e.read(1).c_str(), e.live()));
    return true;
}
bool emit_popcnt(Emit& e) { return from_one(e, "x64_popcnt"); }
bool emit_lzcnt(Emit& e) { return from_one(e, "x64_lzcnt"); }
bool emit_tzcnt(Emit& e) { return from_one(e, "x64_tzcnt"); }
bool emit_blsi(Emit& e) { return from_one(e, "x64_blsi"); }
bool emit_blsmsk(Emit& e) { return from_one(e, "x64_blsmsk"); }
bool emit_blsr(Emit& e) { return from_one(e, "x64_blsr"); }

bool from_two(Emit& e, const char* helper) {           // dst = helper(first, second)
    e.write(0, e.format("%s<%s>(c, %s, %s, 0x%x)", helper, Emit::type(e.bits(0)), e.read(1).c_str(), e.read(2).c_str(), e.live()));
    return true;
}
bool emit_andn(Emit& e) { return from_two(e, "x64_andn"); }
bool emit_bextr(Emit& e) { return e.is_register(2) && from_two(e, "x64_bextr"); }      // with an immediate: TBM, which the console does not have

bool emit_crc32(Emit& e) {                             // the width of the data is the source's; the result has 32 bits and clears the rest
    e.write(0, e.format("x64_crc32<%s>(uint32_t(%s), %s)", Emit::type(e.bits(1)), e.read(0).c_str(), e.read(1).c_str()));
    return true;
}

}  // namespace

void register_bits(Registry& r) {
    r.add(ZYDIS_MNEMONIC_SHL, &emit_shl);
    r.add(ZYDIS_MNEMONIC_SHR, &emit_shr);
    r.add(ZYDIS_MNEMONIC_SAR, &emit_sar);
    r.add(ZYDIS_MNEMONIC_ROL, &emit_rol);
    r.add(ZYDIS_MNEMONIC_ROR, &emit_ror);
    r.add(ZYDIS_MNEMONIC_RCL, &emit_rcl);
    r.add(ZYDIS_MNEMONIC_RCR, &emit_rcr);
    r.add(ZYDIS_MNEMONIC_SHLD, &emit_shld);
    r.add(ZYDIS_MNEMONIC_SHRD, &emit_shrd);
    r.add(ZYDIS_MNEMONIC_BT, &emit_bt);
    r.add(ZYDIS_MNEMONIC_BTS, &emit_bts);
    r.add(ZYDIS_MNEMONIC_BTR, &emit_btr);
    r.add(ZYDIS_MNEMONIC_BTC, &emit_btc);
    r.add(ZYDIS_MNEMONIC_BSF, &emit_bsf);
    r.add(ZYDIS_MNEMONIC_BSR, &emit_bsr);
    r.add(ZYDIS_MNEMONIC_POPCNT, &emit_popcnt);
    r.add(ZYDIS_MNEMONIC_LZCNT, &emit_lzcnt);
    r.add(ZYDIS_MNEMONIC_TZCNT, &emit_tzcnt);
    r.add(ZYDIS_MNEMONIC_ANDN, &emit_andn);
    r.add(ZYDIS_MNEMONIC_BEXTR, &emit_bextr);
    r.add(ZYDIS_MNEMONIC_BLSI, &emit_blsi);
    r.add(ZYDIS_MNEMONIC_BLSMSK, &emit_blsmsk);
    r.add(ZYDIS_MNEMONIC_BLSR, &emit_blsr);
    r.add(ZYDIS_MNEMONIC_CRC32, &emit_crc32);
}

}  // namespace nue::x64recomp
