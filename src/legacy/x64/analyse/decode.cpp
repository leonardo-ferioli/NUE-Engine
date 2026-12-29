// The decoder (Zydis) as the analysis and the emitter see it.
#include "program.h"

#include <algorithm>

namespace nue::x64recomp {
namespace {

const ZydisDecoder& decoder() {
    static const ZydisDecoder d = [] {
        ZydisDecoder made;
        ZydisDecoderInit(&made, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
        return made;
    }();
    return d;
}

// Instructions that the code of a title never has: the program would stop at once. Where one is decoded there is data, not code.
bool never_in_a_title(const ZydisDecodedInstruction& i) {
    switch (i.mnemonic) {
    case ZYDIS_MNEMONIC_HLT: return false;             // privileged, but a trap put on purpose (and the end of instruction tests)
    case ZYDIS_MNEMONIC_IN: case ZYDIS_MNEMONIC_OUT: case ZYDIS_MNEMONIC_INSB: case ZYDIS_MNEMONIC_INSD: case ZYDIS_MNEMONIC_INSW:
    case ZYDIS_MNEMONIC_OUTSB: case ZYDIS_MNEMONIC_OUTSD: case ZYDIS_MNEMONIC_OUTSW: case ZYDIS_MNEMONIC_CLI: case ZYDIS_MNEMONIC_STI:
    case ZYDIS_MNEMONIC_IRET: case ZYDIS_MNEMONIC_IRETD: case ZYDIS_MNEMONIC_IRETQ: return true;
    default: return (i.attributes & ZYDIS_ATTRIB_IS_PRIVILEGED) != 0;
    }
}

}  // namespace

bool decode(const Image& image, uint64_t rva, Decoded& out) {
    const Section* s = image.section_of(rva);
    if (!s || !s->execute || !image.inside(rva)) return false;
    const uint64_t left = std::min<uint64_t>({ZYDIS_MAX_INSTRUCTION_LENGTH, s->rva + s->size - rva, image.memory.size() - rva});
    if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(&decoder(), image.memory.data() + rva, left, &out.info, out.operands))) return false;
    out.rva = rva;
    return !never_in_a_title(out.info);
}

std::string text_of(const Decoded& code) {
    static const ZydisFormatter formatter = [] {
        ZydisFormatter made;
        ZydisFormatterInit(&made, ZYDIS_FORMATTER_STYLE_INTEL);
        ZydisFormatterSetProperty(&made, ZYDIS_FORMATTER_PROP_HEX_UPPERCASE, ZYAN_FALSE);
        return made;
    }();
    char text[160];
    if (!ZYAN_SUCCESS(ZydisFormatterFormatInstruction(&formatter, &code.info, code.operands, code.info.operand_count_visible, text, sizeof text, code.rva, nullptr)))
        return ZydisMnemonicGetString(code.info.mnemonic);
    return text;
}

uint64_t target_of(const Decoded& code, unsigned operand) {
    if (operand >= code.info.operand_count) return kNone;
    const ZydisDecodedOperand& o = code.operands[operand];
    const bool branch = o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE && o.imm.is_relative;
    const bool relative = o.type == ZYDIS_OPERAND_TYPE_MEMORY && o.mem.base == ZYDIS_REGISTER_RIP;
    ZyanU64 address = 0;
    if ((!branch && !relative) || !ZYAN_SUCCESS(ZydisCalcAbsoluteAddress(&code.info, &o, code.rva, &address))) return kNone;
    return address;
}

const Import* import_of(const Image& image, const Decoded& code, unsigned operand) {
    if (code.info.operand_count_visible <= operand || code.operands[operand].type != ZYDIS_OPERAND_TYPE_MEMORY) return nullptr;
    uint64_t slot = target_of(code, operand);
    const ZydisDecodedOperandMem& m = code.operands[operand].mem;
    if (slot == kNone && m.base == ZYDIS_REGISTER_NONE && m.index == ZYDIS_REGISTER_NONE && m.segment != ZYDIS_REGISTER_FS && m.segment != ZYDIS_REGISTER_GS)
        slot = static_cast<uint64_t>(m.disp.value) - image.preferred_base;                      // an image that works at one address only
    const auto it = std::lower_bound(image.imports.begin(), image.imports.end(), slot, [](const Import& i, uint64_t v) { return i.slot < v; });
    return it != image.imports.end() && it->slot == slot ? &*it : nullptr;
}

}  // namespace nue::x64recomp
