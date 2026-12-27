// The VEX forms that are not lane instructions (emit_avx.cpp): moves to memory, of a part of a register, and to and from general registers; compares and tests
// that set flags; single elements; conversions with a general register or between elements of different widths, half floats among them. Helpers:
// include/nue_legacy/x64/x64_avx.h, and those of the SSE families where they fit.
#include "avx.h"

namespace nue::x64recomp {
namespace {

bool is_vector(const Emit& e, unsigned i) { return is_xmm(e, i) || is_ymm(e, i); }

// ---- moves

// The whole register, or its low 4 or 8 bytes: as many as the memory operand has. Alignment is not checked, and the hint of vmovntps and its kin is not taken.
bool emit_store(Emit& e) {
    if (!e.is_memory(0) || !is_vector(e, 1)) return false;
    e.line("x64_vstore(%s, c.v[%u], %u);", e.address(0).c_str(), e.vector_index(1), e.bits(0) / 8);
    return true;
}
bool emit_store_high(Emit& e) {                        // vmovhps, vmovhpd
    if (!e.is_memory(0)) return false;
    e.line("x64_store_high(%s, c.v[%u]);", e.address(0).c_str(), e.vector_index(1));
    return true;
}
bool emit_load_low(Emit& e) {                          // vmovss vmovsd vmovd vmovq from memory: the rest of the register becomes 0
    if (e.count() != 2 || !is_xmm(e, 0) || !e.is_memory(1)) return false;
    write_vex(e, Sources::One, "x64_movaps", {}, e.bits(1) / 8);
    return true;
}
bool emit_merge(Emit& e) {                             // vmovss vmovsd between registers: the low element of the second source, the rest of the first
    if (e.count() != 3) return false;
    write_vex(e, Sources::Two, e.in.is(ZYDIS_MNEMONIC_VMOVSS) ? "x64_movss" : "x64_movsd", {});
    return true;
}
bool emit_movq(Emit& e) {                              // between vector registers
    if (!is_xmm(e, 0) || !is_xmm(e, 1)) return false;
    write_vex(e, Sources::One, "x64_movq", {});
    return true;
}
bool emit_general(Emit& e) {                           // vmovd vmovq between a vector and a general register: what the functions above leave
    if (!e.is_register(0) || !e.is_register(1)) return false;
    if (is_xmm(e, 0)) e.line("%s(c.v[%u], %s);", e.bits(1) == 64 ? "x64_vmovq" : "x64_vmovd", e.vector_index(0), e.read(1).c_str());
    else e.write(0, e.format("%s(c.v[%u])", e.bits(0) == 64 ? "x64_low_qword" : "x64_low_dword", e.vector_index(1)));
    return true;
}
bool emit_signs(Emit& e) {
    const char* helper = "x64_pmovmskb";
    if (e.in.is(ZYDIS_MNEMONIC_VMOVMSKPS)) helper = is_ymm(e, 1) ? "x64_vmovmskps256" : "x64_movmskps";
    if (e.in.is(ZYDIS_MNEMONIC_VMOVMSKPD)) helper = is_ymm(e, 1) ? "x64_vmovmskpd256" : "x64_movmskpd";
    e.write(0, e.format("%s(c.v[%u])", helper, e.vector_index(1)));
    return true;
}
bool emit_maskmovdqu(Emit& e) {                        // operand 2 is a hidden one: the memory at rdi, with the segment and the address size of the prefixes
    e.line("x64_maskmovdqu(%s, c.v[%u], c.v[%u]);", e.address(2).c_str(), e.vector_index(0), e.vector_index(1));
    return true;
}

// ---- flags

bool set_flags(Emit& e, const char* helper, unsigned bytes) {
    e.line("{");
    const std::string source = e.vector(1, bytes);
    e.line("%s(c, c.v[%u], %s, 0x%x); }", helper, e.vector_index(0), source.c_str(), e.live());
    return true;
}
bool emit_comiss(Emit& e) { return set_flags(e, "x64_comiss", 4); }
bool emit_comisd(Emit& e) { return set_flags(e, "x64_comisd", 8); }
bool emit_vptest(Emit& e) { return is_ymm(e, 0) ? set_flags(e, "x64_vptest256", 32) : set_flags(e, "x64_ptest", 16); }
bool emit_vtestps(Emit& e) { return is_ymm(e, 0) ? set_flags(e, "x64_vtestps256", 32) : set_flags(e, "x64_vtestps128", 16); }
bool emit_vtestpd(Emit& e) { return is_ymm(e, 0) ? set_flags(e, "x64_vtestpd256", 32) : set_flags(e, "x64_vtestpd128", 16); }

// ---- single elements

// To a general register, whose other bits become 0, or to as many bytes of memory as the element has. Bits of the immediate past the last element mean nothing.
bool extract(Emit& e, const char* helper, unsigned elements) {
    e.write(0, e.format("%s<%u>(c.v[%u])", helper, immediate_of(e) & (elements - 1), e.vector_index(1)));
    return true;
}
bool emit_vpextrb(Emit& e) { return extract(e, "x64_pextrb", 16); }
bool emit_vpextrw(Emit& e) { return extract(e, "x64_pextrw", 8); }
bool emit_vpextrd(Emit& e) { return extract(e, "x64_pextrd", 4); }
bool emit_vpextrq(Emit& e) { return extract(e, "x64_pextrq", 2); }
bool emit_vextractps(Emit& e) { return extract(e, "x64_extractps", 4); }

bool insert(Emit& e, const char* helper, unsigned elements) {
    e.line("%s<%u>(c.v[%u], c.v[%u], %s);", helper, immediate_of(e) & (elements - 1), e.vector_index(0), e.vector_index(1), e.read(2).c_str());
    return true;
}
bool emit_vpinsrb(Emit& e) { return insert(e, "x64_vpinsrb", 16); }
bool emit_vpinsrw(Emit& e) { return insert(e, "x64_vpinsrw", 8); }
bool emit_vpinsrd(Emit& e) { return insert(e, "x64_vpinsrd", 4); }
bool emit_vpinsrq(Emit& e) { return insert(e, "x64_vpinsrq", 2); }

bool emit_vinsertps(Emit& e) {
    // In memory there is one float: bits 6 and 7, which choose one of the four of a register, mean nothing.
    write_vex(e, Sources::Two, e.format("x64_insertps<0x%x>", immediate_of(e) & (e.is_memory(2) ? 0x3Fu : 0xFFu)), {}, 4);
    return true;
}

// ---- conversions with a general register

bool from_integer(Emit& e, const char* helper) {
    const char* type = Emit::type(e.bits(2), true);
    e.line("%s<%s>(c.v[%u], c.v[%u], %s(%s));", helper, type, e.vector_index(0), e.vector_index(1), type, e.read(2).c_str());
    return true;
}
bool emit_vcvtsi2ss(Emit& e) { return from_integer(e, "x64_vcvtsi2ss"); }
bool emit_vcvtsi2sd(Emit& e) { return from_integer(e, "x64_vcvtsi2sd"); }

bool to_integer(Emit& e, const char* helper, unsigned bytes) {
    e.line("{");
    const std::string source = e.vector(1, bytes);
    e.write(0, e.format("%s<%s>(%s)", helper, Emit::type(e.bits(0)), source.c_str()));
    e.line("}");
    return true;
}
bool emit_vcvtss2si(Emit& e) { return to_integer(e, "x64_cvtss2si", 4); }
bool emit_vcvttss2si(Emit& e) { return to_integer(e, "x64_cvttss2si", 4); }
bool emit_vcvtsd2si(Emit& e) { return to_integer(e, "x64_cvtsd2si", 8); }
bool emit_vcvttsd2si(Emit& e) { return to_integer(e, "x64_cvttsd2si", 8); }

// ---- conversions between elements of different widths: a form of 256 bits is not that of 128 done twice

bool widen(Emit& e, const char* helper) {              // 8 bytes into 128 bits, or 16 into 256
    if (!is_ymm(e, 0)) { write_vex(e, Sources::One, helper, {}, 8); return true; }
    e.line("{");
    const std::string source = e.vector(1, 16);
    e.line("x64_vwiden<%s>(c.v[%u], %s); }", helper, e.vector_index(0), source.c_str());
    return true;
}
bool emit_vcvtdq2pd(Emit& e) { return widen(e, "x64_cvtdq2pd"); }
bool emit_vcvtps2pd(Emit& e) { return widen(e, "x64_cvtps2pd"); }
bool emit_vcvtph2ps(Emit& e) { return widen(e, "x64_cvtph2ps"); }

bool narrow(Emit& e, const char* helper) {             // the destination is an xmm register either way; the source says which form it is
    if (e.bits(1) != 256) { write_vex(e, Sources::One, helper, {}, 16); return true; }
    e.line("{");
    const std::string source = e.vector(1, 32);
    e.line("x64_vnarrow<%s>(c.v[%u], %s); }", helper, e.vector_index(0), source.c_str());
    return true;
}
bool emit_vcvtpd2dq(Emit& e) { return narrow(e, "x64_cvtpd2dq"); }
bool emit_vcvttpd2dq(Emit& e) { return narrow(e, "x64_cvttpd2dq"); }
bool emit_vcvtpd2ps(Emit& e) { return narrow(e, "x64_cvtpd2ps"); }

bool emit_vcvtps2ph(Emit& e) {
    const bool whole = is_ymm(e, 1);
    const unsigned i = immediate_of(e);
    const std::string mode = (i & 4) != 0 ? std::string("c.mxcsr >> 13 & 3") : e.format("%u", i & 3);
    const std::string value = e.format("x64_vcvtps2ph%s(c.v[%u], %s)", whole ? "256" : "128", e.vector_index(1), mode.c_str());
    if (e.is_memory(0)) e.line("x64_vstore(%s, %s, %u);", e.address(0).c_str(), value.c_str(), whole ? 16u : 8u);
    else e.line("c.v[%u] = %s;", e.vector_index(0), value.c_str());
    return true;
}

}  // namespace

void register_avx_moves(Registry& r) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVAPS, ZYDIS_MNEMONIC_VMOVUPS, ZYDIS_MNEMONIC_VMOVAPD, ZYDIS_MNEMONIC_VMOVUPD, ZYDIS_MNEMONIC_VMOVDQA,
                                  ZYDIS_MNEMONIC_VMOVDQU, ZYDIS_MNEMONIC_VMOVNTPS, ZYDIS_MNEMONIC_VMOVNTPD, ZYDIS_MNEMONIC_VMOVNTDQ, ZYDIS_MNEMONIC_VMOVLPS,
                                  ZYDIS_MNEMONIC_VMOVLPD, ZYDIS_MNEMONIC_VMOVSS, ZYDIS_MNEMONIC_VMOVSD, ZYDIS_MNEMONIC_VMOVD, ZYDIS_MNEMONIC_VMOVQ})
        r.add(m, &console_avx<emit_store>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVHPS, ZYDIS_MNEMONIC_VMOVHPD}) r.add(m, &console_avx<emit_store_high>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVSS, ZYDIS_MNEMONIC_VMOVSD, ZYDIS_MNEMONIC_VMOVD, ZYDIS_MNEMONIC_VMOVQ})
        r.add(m, &console_avx<emit_load_low>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVSS, ZYDIS_MNEMONIC_VMOVSD}) r.add(m, &console_avx<emit_merge>);
    r.add(ZYDIS_MNEMONIC_VMOVQ, &console_avx<emit_movq>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVD, ZYDIS_MNEMONIC_VMOVQ}) r.add(m, &console_avx<emit_general>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VMOVMSKPS, ZYDIS_MNEMONIC_VMOVMSKPD, ZYDIS_MNEMONIC_VPMOVMSKB}) r.add(m, &console_avx<emit_signs>);
    r.add(ZYDIS_MNEMONIC_VMASKMOVDQU, &console_avx<emit_maskmovdqu>);

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCOMISS, ZYDIS_MNEMONIC_VUCOMISS}) r.add(m, &console_avx<emit_comiss>);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_VCOMISD, ZYDIS_MNEMONIC_VUCOMISD}) r.add(m, &console_avx<emit_comisd>);
    r.add(ZYDIS_MNEMONIC_VPTEST, &console_avx<emit_vptest>);
    r.add(ZYDIS_MNEMONIC_VTESTPS, &console_avx<emit_vtestps>);
    r.add(ZYDIS_MNEMONIC_VTESTPD, &console_avx<emit_vtestpd>);

    r.add(ZYDIS_MNEMONIC_VPEXTRB, &console_avx<emit_vpextrb>);
    r.add(ZYDIS_MNEMONIC_VPEXTRW, &console_avx<emit_vpextrw>);
    r.add(ZYDIS_MNEMONIC_VPEXTRD, &console_avx<emit_vpextrd>);
    r.add(ZYDIS_MNEMONIC_VPEXTRQ, &console_avx<emit_vpextrq>);
    r.add(ZYDIS_MNEMONIC_VEXTRACTPS, &console_avx<emit_vextractps>);
    r.add(ZYDIS_MNEMONIC_VPINSRB, &console_avx<emit_vpinsrb>);
    r.add(ZYDIS_MNEMONIC_VPINSRW, &console_avx<emit_vpinsrw>);
    r.add(ZYDIS_MNEMONIC_VPINSRD, &console_avx<emit_vpinsrd>);
    r.add(ZYDIS_MNEMONIC_VPINSRQ, &console_avx<emit_vpinsrq>);
    r.add(ZYDIS_MNEMONIC_VINSERTPS, &console_avx<emit_vinsertps>);

    r.add(ZYDIS_MNEMONIC_VCVTSI2SS, &console_avx<emit_vcvtsi2ss>);
    r.add(ZYDIS_MNEMONIC_VCVTSI2SD, &console_avx<emit_vcvtsi2sd>);
    r.add(ZYDIS_MNEMONIC_VCVTSS2SI, &console_avx<emit_vcvtss2si>);
    r.add(ZYDIS_MNEMONIC_VCVTTSS2SI, &console_avx<emit_vcvttss2si>);
    r.add(ZYDIS_MNEMONIC_VCVTSD2SI, &console_avx<emit_vcvtsd2si>);
    r.add(ZYDIS_MNEMONIC_VCVTTSD2SI, &console_avx<emit_vcvttsd2si>);
    r.add(ZYDIS_MNEMONIC_VCVTDQ2PD, &console_avx<emit_vcvtdq2pd>);
    r.add(ZYDIS_MNEMONIC_VCVTPS2PD, &console_avx<emit_vcvtps2pd>);
    r.add(ZYDIS_MNEMONIC_VCVTPD2DQ, &console_avx<emit_vcvtpd2dq>);
    r.add(ZYDIS_MNEMONIC_VCVTTPD2DQ, &console_avx<emit_vcvttpd2dq>);
    r.add(ZYDIS_MNEMONIC_VCVTPD2PS, &console_avx<emit_vcvtpd2ps>);
    r.add(ZYDIS_MNEMONIC_VCVTPH2PS, &console_avx<emit_vcvtph2ps>);
    r.add(ZYDIS_MNEMONIC_VCVTPS2PH, &console_avx<emit_vcvtps2ph>);
}

}  // namespace nue::x64recomp
