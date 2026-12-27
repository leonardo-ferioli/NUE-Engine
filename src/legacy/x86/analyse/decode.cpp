#include "analyse/decode.hpp"

namespace nue::legacy::x86::tool {

Decoder::Decoder(const Program& program) : program_(program) {
    ZydisDecoderInit(&decoder_, ZYDIS_MACHINE_MODE_LEGACY_32, ZYDIS_STACK_WIDTH_32);
    ZydisFormatterInit(&formatter_, ZYDIS_FORMATTER_STYLE_INTEL);
}

Insn Decoder::at(uint32_t address) const {
    Insn i;
    i.address = address;
    const Section* s = program_.find(address);
    if (!s || !s->execute) return i;
    // The last bytes of an instruction may lie past the bytes of the file, where memory is zero.
    uint8_t bytes[ZYDIS_MAX_INSTRUCTION_LENGTH] = {};
    const uint32_t offset = address - s->address;
    uint32_t count = 0;
    for (; count < sizeof(bytes) && offset + count < s->size; ++count) bytes[count] = offset + count < s->bytes.size() ? s->bytes[offset + count] : 0;
    if (offset >= s->bytes.size()) return i;
    i.valid = ZYAN_SUCCESS(ZydisDecoderDecodeFull(&decoder_, bytes, count, &i.d, i.op));
    return i;
}

Flow Decoder::flow(const Insn& i) const {
    Flow f;
    if (!i.valid) { f.kind = Flow::Stop; return f; }
    f.next = i.end();
    const bool relative = i.operands() > 0 && is_immediate(i.op[0]) && i.op[0].imm.is_relative;
    switch (i.d.meta.category) {
    case ZYDIS_CATEGORY_CALL:
        if (relative && i.relative() == i.end()) return f;                  // call $+5: pushes its own address
        f.kind = relative ? Flow::Call : i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR ? Flow::Stop : Flow::IndirectCall;
        if (relative) f.target = i.relative();
        return f;
    case ZYDIS_CATEGORY_COND_BR:
        f.kind = Flow::Branch;
        f.target = i.relative();
        return f;
    case ZYDIS_CATEGORY_UNCOND_BR:
        f.kind = relative ? Flow::Jump : i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR ? Flow::Stop : Flow::IndirectJump;
        if (relative) f.target = i.relative();
        return f;
    case ZYDIS_CATEGORY_RET:
        f.kind = Flow::Return;
        return f;
    default: break;
    }
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_INT3: case ZYDIS_MNEMONIC_UD0: case ZYDIS_MNEMONIC_UD1: case ZYDIS_MNEMONIC_UD2: case ZYDIS_MNEMONIC_HLT: f.kind = Flow::Stop; break;
    case ZYDIS_MNEMONIC_INT:                                                // int 2Dh asks the kernel's debugger something; the kernel skips the int3 behind it
        if (i.op[0].imm.value.u == 0x2D) {
            const std::span<const uint8_t> after = program_.bytes(i.end(), 1);
            if (!after.empty() && after[0] == 0xCC) ++f.next;
        }
        break;
    default: break;
    }
    return f;
}

std::string Decoder::text(const Insn& i) const {
    if (!i.valid) return "(no instruction)";
    char buffer[256];
    if (ZYAN_FAILED(ZydisFormatterFormatInstruction(&formatter_, &i.d, i.op, i.operands(), buffer, sizeof(buffer), i.address, ZYAN_NULL))) return "?";
    return buffer;
}

}  // namespace nue::legacy::x86::tool
