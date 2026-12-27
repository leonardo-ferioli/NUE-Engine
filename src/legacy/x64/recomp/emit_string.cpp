// nue_x64_recomp, family "string": movs stos lods cmps scas, 8 to 64 bits, alone and with rep, repe and repne.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_string.h. Table and differences: notes/memory_ops.md.
#include "families.h"

namespace nue::x64recomp {
namespace {

bool emit_string(Emit& e) {
    if (e.in.info.meta.category != ZYDIS_CATEGORY_STRINGOP) return false;            // movsd and cmpsd are SSE2's too

    // The operands are hidden ones: the element's width is that of the memory, and a segment prefix shows on the source alone.
    unsigned bits = 0;
    const char* segment = "0";
    for (unsigned i = 0; i < e.in.info.operand_count; ++i) {
        const ZydisDecodedOperand& o = e.operand(i);
        if (o.type != ZYDIS_OPERAND_TYPE_MEMORY) continue;
        bits = o.size;
        if (o.mem.segment == ZYDIS_REGISTER_FS) segment = "c.fs_base";
        if (o.mem.segment == ZYDIS_REGISTER_GS) segment = "c.gs_base";
    }
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64) return false;
    const std::string types = e.format("%s, %s", Emit::type(bits), e.in.info.address_width == 32 ? "uint32_t" : "uint64_t");

    // Both prefixes repeat movs, stos and lods; for cmps and scas F3 is repe and F2 repne.
    const bool while_different = (e.in.info.attributes & ZYDIS_ATTRIB_HAS_REPNE) != 0;
    const bool repeats = while_different || (e.in.info.attributes & (ZYDIS_ATTRIB_HAS_REP | ZYDIS_ATTRIB_HAS_REPE)) != 0;
    const char* rep = repeats ? "rep_" : "";
    const char* ordered = !repeats ? "" : e.function.plain_memory ? ", false" : ", true";
    const std::string compared = types + (!repeats ? "" : while_different ? ", false" : ", true");

    switch (e.in.info.mnemonic) {
    case ZYDIS_MNEMONIC_MOVSB: case ZYDIS_MNEMONIC_MOVSW: case ZYDIS_MNEMONIC_MOVSD: case ZYDIS_MNEMONIC_MOVSQ:
        e.line("x64_%smovs<%s>(c, %s%s);", rep, types.c_str(), segment, ordered);
        return true;
    case ZYDIS_MNEMONIC_STOSB: case ZYDIS_MNEMONIC_STOSW: case ZYDIS_MNEMONIC_STOSD: case ZYDIS_MNEMONIC_STOSQ:
        e.line("x64_%sstos<%s>(c%s);", rep, types.c_str(), ordered);
        return true;
    case ZYDIS_MNEMONIC_LODSB: case ZYDIS_MNEMONIC_LODSW: case ZYDIS_MNEMONIC_LODSD: case ZYDIS_MNEMONIC_LODSQ:
        e.line("x64_%slods<%s>(c, %s);", rep, types.c_str(), segment);
        return true;
    case ZYDIS_MNEMONIC_CMPSB: case ZYDIS_MNEMONIC_CMPSW: case ZYDIS_MNEMONIC_CMPSD: case ZYDIS_MNEMONIC_CMPSQ:
        e.line("x64_%scmps<%s>(c, %s, 0x%x);", rep, compared.c_str(), segment, e.live());
        return true;
    case ZYDIS_MNEMONIC_SCASB: case ZYDIS_MNEMONIC_SCASW: case ZYDIS_MNEMONIC_SCASD: case ZYDIS_MNEMONIC_SCASQ:
        e.line("x64_%sscas<%s>(c, 0x%x);", rep, compared.c_str(), e.live());
        return true;
    default: return false;
    }
}

}  // namespace

void register_string(Registry& r) {
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVSB, ZYDIS_MNEMONIC_MOVSW, ZYDIS_MNEMONIC_MOVSD, ZYDIS_MNEMONIC_MOVSQ, ZYDIS_MNEMONIC_STOSB, ZYDIS_MNEMONIC_STOSW, ZYDIS_MNEMONIC_STOSD,
                                  ZYDIS_MNEMONIC_STOSQ, ZYDIS_MNEMONIC_LODSB, ZYDIS_MNEMONIC_LODSW, ZYDIS_MNEMONIC_LODSD, ZYDIS_MNEMONIC_LODSQ, ZYDIS_MNEMONIC_CMPSB, ZYDIS_MNEMONIC_CMPSW,
                                  ZYDIS_MNEMONIC_CMPSD, ZYDIS_MNEMONIC_CMPSQ, ZYDIS_MNEMONIC_SCASB, ZYDIS_MNEMONIC_SCASW, ZYDIS_MNEMONIC_SCASD, ZYDIS_MNEMONIC_SCASQ})
        r.add(m, &emit_string);
}

}  // namespace nue::x64recomp
