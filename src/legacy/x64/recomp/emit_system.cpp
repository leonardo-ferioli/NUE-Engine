// nue_x64_recomp, family "system": what belongs to no other one. cpuid xgetbv rdtsc rdtscp syscall, traps, hints and fences; MXCSR; fxsave, xsave and their kin; AES, the
// carry-less product, the string compares of SSE4.2, with their VEX forms; SSE4A. Helpers: include/nue_legacy/x64/x64_system.h, most of them functions of the run time. What
// is covered and where it differs from the processor: notes/system.md.
#include "avx.h"
#include "families.h"

namespace nue::x64recomp {
namespace {

bool emit_nothing(Emit&) { return true; }              // hints, and orders the generated code already keeps

bool emit_plain(Emit& e) {
    switch (e.in.info.mnemonic) {
    case ZYDIS_MNEMONIC_CPUID: e.line("x64_cpuid(c);"); return true;
    case ZYDIS_MNEMONIC_XGETBV: e.line("x64_xgetbv(c);"); return true;
    case ZYDIS_MNEMONIC_RDTSC: e.line("x64_read_tsc(c);"); return true;
    case ZYDIS_MNEMONIC_RDTSCP: e.line("x64_read_tsc(c); c.r[1] = 0;"); return true;      // ecx: the processor's number
    case ZYDIS_MNEMONIC_SYSCALL: e.line("x64_syscall(c);"); return true;
    case ZYDIS_MNEMONIC_PAUSE: e.line("x64_pause(c);"); return true;
    case ZYDIS_MNEMONIC_MFENCE: e.line("x64_fence();"); return true;
    default: return false;
    }
}

// int 0x29 (Windows' fail fast) and int 0x2C (an assertion) among them.
bool emit_trap(Emit& e) { e.trap(text_of(e.in).c_str()); return true; }

// ---- MXCSR, and the state as a whole

// Between two barriers, or the compiler may move a division to the other side of an instruction that changes how it rounds.
void change_mode(Emit& e, const std::string& call) { e.line("x64_mode_barrier(c); %s; x64_mode_barrier(c);", call.c_str()); }

bool emit_ldmxcsr(Emit& e) {
    change_mode(e, e.format("x64_ldmxcsr(c, %s, %s)", e.read(0).c_str(), e.image(e.in.rva).c_str()));
    return true;
}
bool emit_stmxcsr(Emit& e) { e.write(0, "c.mxcsr"); return true; }

// The 64 in some of the names is the width of two pointers in the image that are always 0 here, so those are the same.
bool emit_save(Emit& e) {
    const ZydisMnemonic m = e.in.info.mnemonic;
    const char* helper = "x64_xsaveopt";
    if (m == ZYDIS_MNEMONIC_FXSAVE || m == ZYDIS_MNEMONIC_FXSAVE64) helper = "x64_fxsave";
    if (m == ZYDIS_MNEMONIC_XSAVE || m == ZYDIS_MNEMONIC_XSAVE64) helper = "x64_xsave";
    e.line("%s(c, %s);", helper, e.address(0).c_str());
    return true;
}
bool emit_restore(Emit& e) {
    const bool fx = e.in.is(ZYDIS_MNEMONIC_FXRSTOR) || e.in.is(ZYDIS_MNEMONIC_FXRSTOR64);
    change_mode(e, e.format("%s(c, %s, %s)", fx ? "x64_fxrstor" : "x64_xrstor", e.address(0).c_str(), e.image(e.in.rva).c_str()));
    return true;
}

// ---- AES, carry-less product: 16 bytes at a time

struct Block { ZydisMnemonic legacy, vex; const char* helper; bool one_source, immediate; };
constexpr Block kBlocks[] = {
    {ZYDIS_MNEMONIC_AESENC, ZYDIS_MNEMONIC_VAESENC, "x64_aesenc", false, false},
    {ZYDIS_MNEMONIC_AESENCLAST, ZYDIS_MNEMONIC_VAESENCLAST, "x64_aesenclast", false, false},
    {ZYDIS_MNEMONIC_AESDEC, ZYDIS_MNEMONIC_VAESDEC, "x64_aesdec", false, false},
    {ZYDIS_MNEMONIC_AESDECLAST, ZYDIS_MNEMONIC_VAESDECLAST, "x64_aesdeclast", false, false},
    {ZYDIS_MNEMONIC_AESIMC, ZYDIS_MNEMONIC_VAESIMC, "x64_aesimc", true, false},
    {ZYDIS_MNEMONIC_AESKEYGENASSIST, ZYDIS_MNEMONIC_VAESKEYGENASSIST, "x64_aeskeygenassist", true, true},
    {ZYDIS_MNEMONIC_PCLMULQDQ, ZYDIS_MNEMONIC_VPCLMULQDQ, "x64_pclmulqdq", false, true}};

bool emit_block(Emit& e) {
    // The mnemonics have forms of 256 bits and with other registers that came later; those are not on the console.
    const ZydisISASet set = e.in.info.meta.isa_set;
    if (set != ZYDIS_ISA_SET_AES && set != ZYDIS_ISA_SET_AVXAES && set != ZYDIS_ISA_SET_PCLMULQDQ && set != ZYDIS_ISA_SET_AVX) return false;
    for (const Block& b : kBlocks) {
        const bool vex = e.in.is(b.vex);
        if (!vex && !e.in.is(b.legacy)) continue;
        const std::string helper = b.immediate ? e.format("%s<0x%x>", b.helper, immediate_of(e)) : std::string(b.helper);
        if (vex) { write_vex(e, b.one_source ? Sources::One : Sources::Two, helper, {}); return true; }
        e.line("{");
        const std::string source = e.vector(1, 16);
        e.line("%s(c.v[%u], %s); }", helper.c_str(), e.vector_index(0), source.c_str());
        return true;
    }
    return false;
}

// ---- string compares

// With lengths in registers there is a hidden operand after the three: eax, or rax with the bit W, and then rdx counts whole as well.
bool emit_strings(Emit& e) {
    const ZydisMnemonic m = e.in.info.mnemonic;
    const bool vex = e.in.info.encoding == ZYDIS_INSTRUCTION_ENCODING_VEX;
    const bool lengths = m == ZYDIS_MNEMONIC_PCMPESTRI || m == ZYDIS_MNEMONIC_VPCMPESTRI || m == ZYDIS_MNEMONIC_PCMPESTRM || m == ZYDIS_MNEMONIC_VPCMPESTRM;
    const bool mask = m == ZYDIS_MNEMONIC_PCMPISTRM || m == ZYDIS_MNEMONIC_VPCMPISTRM || m == ZYDIS_MNEMONIC_PCMPESTRM || m == ZYDIS_MNEMONIC_VPCMPESTRM;
    std::string arguments = e.format("0x%x", immediate_of(e));
    if (lengths) arguments += e.operand(e.count()).reg.value == ZYDIS_REGISTER_RAX ? ", uint64_t" : ", uint32_t";
    if (mask) arguments += vex ? ", true" : ", false";
    e.line("{");
    const std::string source = e.vector(1, 16);
    e.line("x64_pcmp%sstr%s<%s>(c, c.v[%u], %s, 0x%x); }", lengths ? "e" : "i", mask ? "m" : "i", arguments.c_str(), e.vector_index(0), source.c_str(), e.live());
    return true;
}

// ---- SSE4A

bool emit_extrq(Emit& e) {
    const unsigned d = e.vector_index(0);
    if (e.count() == 3) e.line("x64_extrq(c.v[%u], %u, %u);", d, unsigned(e.operand(1).imm.value.u & 63), unsigned(e.operand(2).imm.value.u & 63));
    else e.line("x64_extrq(c.v[%u], c.v[%u].b[0], c.v[%u].b[1]);", d, e.vector_index(1), e.vector_index(1));
    return true;
}
bool emit_insertq(Emit& e) {                           // the form without immediates has them in the upper half of the source
    const unsigned d = e.vector_index(0), s = e.vector_index(1);
    if (e.count() == 4) e.line("x64_insertq(c.v[%u], c.v[%u].q[0], %u, %u);", d, s, unsigned(e.operand(2).imm.value.u & 63), unsigned(e.operand(3).imm.value.u & 63));
    else e.line("x64_insertq(c.v[%u], c.v[%u].q[0], c.v[%u].b[8], c.v[%u].b[9]);", d, s, s, s);
    return true;
}
bool emit_store_scalar(Emit& e) {                      // movntss, movntsd: the hint is not taken
    e.line("x64_vstore(%s, c.v[%u], %u);", e.address(0).c_str(), e.vector_index(1), e.bits(0) / 8);
    return true;
}

}  // namespace

void register_system(Registry& r) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_NOP, ZYDIS_MNEMONIC_ENDBR64, ZYDIS_MNEMONIC_ENDBR32, ZYDIS_MNEMONIC_PREFETCH, ZYDIS_MNEMONIC_PREFETCHNTA, ZYDIS_MNEMONIC_PREFETCHT0,
                                  ZYDIS_MNEMONIC_PREFETCHT1, ZYDIS_MNEMONIC_PREFETCHT2, ZYDIS_MNEMONIC_PREFETCHW, ZYDIS_MNEMONIC_CLFLUSH, ZYDIS_MNEMONIC_LFENCE, ZYDIS_MNEMONIC_SFENCE})
        r.add(m, &emit_nothing);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CPUID, ZYDIS_MNEMONIC_XGETBV, ZYDIS_MNEMONIC_RDTSC, ZYDIS_MNEMONIC_RDTSCP, ZYDIS_MNEMONIC_SYSCALL, ZYDIS_MNEMONIC_PAUSE, ZYDIS_MNEMONIC_MFENCE})
        r.add(m, &emit_plain);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_INT3, ZYDIS_MNEMONIC_INT, ZYDIS_MNEMONIC_UD0, ZYDIS_MNEMONIC_UD1, ZYDIS_MNEMONIC_UD2, ZYDIS_MNEMONIC_HLT}) r.add(m, &emit_trap);

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_LDMXCSR, ZYDIS_MNEMONIC_VLDMXCSR}) r.add(m, &emit_ldmxcsr);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_STMXCSR, ZYDIS_MNEMONIC_VSTMXCSR}) r.add(m, &emit_stmxcsr);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FXSAVE, ZYDIS_MNEMONIC_FXSAVE64, ZYDIS_MNEMONIC_XSAVE, ZYDIS_MNEMONIC_XSAVE64, ZYDIS_MNEMONIC_XSAVEOPT, ZYDIS_MNEMONIC_XSAVEOPT64})
        r.add(m, &emit_save);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_FXRSTOR, ZYDIS_MNEMONIC_FXRSTOR64, ZYDIS_MNEMONIC_XRSTOR, ZYDIS_MNEMONIC_XRSTOR64}) r.add(m, &emit_restore);

    for (const Block& b : kBlocks) { r.add(b.legacy, &emit_block); r.add(b.vex, &emit_block); }
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PCMPESTRI, ZYDIS_MNEMONIC_PCMPESTRM, ZYDIS_MNEMONIC_PCMPISTRI, ZYDIS_MNEMONIC_PCMPISTRM,
                                  ZYDIS_MNEMONIC_VPCMPESTRI, ZYDIS_MNEMONIC_VPCMPESTRM, ZYDIS_MNEMONIC_VPCMPISTRI, ZYDIS_MNEMONIC_VPCMPISTRM})
        r.add(m, &emit_strings);

    r.add(ZYDIS_MNEMONIC_EXTRQ, &emit_extrq);
    r.add(ZYDIS_MNEMONIC_INSERTQ, &emit_insertq);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVNTSS, ZYDIS_MNEMONIC_MOVNTSD}) r.add(m, &emit_store_scalar);
}

}  // namespace nue::x64recomp
