#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
enum class Repeat { None, Equal, Different };                              // for cmps and scas; movs, stos, lods, ins and outs take either prefix as rep

Repeat repeat(const Insn& i) {
    Repeat r = Repeat::None;
    for (unsigned n = 0; n < i.d.raw.prefix_count; ++n) {
        if (i.d.raw.prefixes[n].value == 0xF3) r = Repeat::Equal;
        if (i.d.raw.prefixes[n].value == 0xF2) r = Repeat::Different;      // the last one counts
    }
    return r;
}
struct Name { const char* text; unsigned bits; bool source, compares; };   // source: reads [esi], whose segment can be overridden
Name name(ZydisMnemonic m) {
    switch (m) {
    case ZYDIS_MNEMONIC_MOVSB: return {"movs", 8, true, false};
    case ZYDIS_MNEMONIC_MOVSW: return {"movs", 16, true, false};
    case ZYDIS_MNEMONIC_MOVSD: return {"movs", 32, true, false};
    case ZYDIS_MNEMONIC_STOSB: return {"stos", 8, false, false};
    case ZYDIS_MNEMONIC_STOSW: return {"stos", 16, false, false};
    case ZYDIS_MNEMONIC_STOSD: return {"stos", 32, false, false};
    case ZYDIS_MNEMONIC_LODSB: return {"lods", 8, true, false};
    case ZYDIS_MNEMONIC_LODSW: return {"lods", 16, true, false};
    case ZYDIS_MNEMONIC_LODSD: return {"lods", 32, true, false};
    case ZYDIS_MNEMONIC_CMPSB: return {"cmps", 8, true, true};
    case ZYDIS_MNEMONIC_CMPSW: return {"cmps", 16, true, true};
    case ZYDIS_MNEMONIC_CMPSD: return {"cmps", 32, true, true};
    case ZYDIS_MNEMONIC_SCASB: return {"scas", 8, false, true};
    case ZYDIS_MNEMONIC_SCASW: return {"scas", 16, false, true};
    case ZYDIS_MNEMONIC_SCASD: return {"scas", 32, false, true};
    case ZYDIS_MNEMONIC_INSB: return {"ins", 8, false, false};
    case ZYDIS_MNEMONIC_INSW: return {"ins", 16, false, false};
    case ZYDIS_MNEMONIC_INSD: return {"ins", 32, false, false};
    case ZYDIS_MNEMONIC_OUTSB: return {"outs", 8, true, false};
    case ZYDIS_MNEMONIC_OUTSW: return {"outs", 16, true, false};
    case ZYDIS_MNEMONIC_OUTSD: return {"outs", 32, true, false};
    default: return {nullptr, 0, false, false};
    }
}
}  // namespace

bool emit_string(Emitter& e) {
    const Insn& i = e.i;
    if (i.d.meta.category != ZYDIS_CATEGORY_STRINGOP && i.d.meta.category != ZYDIS_CATEGORY_IOSTRINGOP) return false;      // SSE2 has a movsd and a cmpsd of its own
    const Name n = name(i.mnemonic());
    if (!n.text) return false;
    const Repeat rep = repeat(i);
    // x86_rep_cmps<0x8D5u, uint8_t, true, 32>(f, ctx, base, 0u);      x86_movs<uint32_t, 32>(ctx, base, 0u);
    std::string s = rep == Repeat::None ? "x86_" : "x86_rep_";
    s += n.text;
    s += '<';
    if (n.compares) s += fmt::format("0x{:X}u, ", e.needed());
    s += Emitter::type(n.bits);
    if (n.compares && rep != Repeat::None) s += rep == Repeat::Equal ? ", true" : ", false";
    s += i.d.address_width == 16 ? ", 16>(" : ", 32>(";
    if (n.compares) s += "f, ";
    s += "ctx, base";
    if (n.source) s += i.has(ZYDIS_ATTRIB_HAS_SEGMENT_FS) ? ", ctx.fs_base" : i.has(ZYDIS_ATTRIB_HAS_SEGMENT_GS) ? ", ctx.gs_base" : ", 0u";
    e.line("{});", s);
    return true;
}

}  // namespace nue::legacy::x86::tool
