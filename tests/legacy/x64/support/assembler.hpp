// A small x86-64 assembler for tests, over Zydis's encoder: what the guests of the tests are written with. Header only; link nue_x64_zydis.
//
//   Assembler a;
//   const Label loop = a.label();
//   a.op(ZYDIS_MNEMONIC_XOR, {reg(ZYDIS_REGISTER_EAX), reg(ZYDIS_REGISTER_EAX)});
//   a.bind(loop);
//   a.op(ZYDIS_MNEMONIC_ADD, {gpr(32, 0), mem(4, ZYDIS_REGISTER_RDI)});
//   a.jump_if(kNotZero, loop);
//   std::vector<uint8_t> code = a.finish();
#pragma once
#include <Zydis/Zydis.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace nue::x64test {

using Label = unsigned;
inline constexpr Label kNoLabel = ~0u;

struct Operand { ZydisEncoderOperand z{}; Label label = kNoLabel; };

inline Operand reg(ZydisRegister r) { Operand o; o.z.type = ZYDIS_OPERAND_TYPE_REGISTER; o.z.reg.value = r; return o; }
inline Operand imm(int64_t v) { Operand o; o.z.type = ZYDIS_OPERAND_TYPE_IMMEDIATE; o.z.imm.s = v; return o; }
inline Operand mem(unsigned bytes, ZydisRegister base, int64_t displacement = 0, ZydisRegister index = ZYDIS_REGISTER_NONE, unsigned scale = 0) {
    Operand o;
    o.z.type = ZYDIS_OPERAND_TYPE_MEMORY;
    o.z.mem.base = base;
    o.z.mem.index = index;
    o.z.mem.scale = static_cast<ZyanU8>(scale);
    o.z.mem.displacement = displacement;
    o.z.mem.size = static_cast<ZyanU16>(bytes);
    return o;
}
inline Operand at(unsigned bytes, Label label) { Operand o = mem(bytes, ZYDIS_REGISTER_RIP, 0x100); o.label = label; return o; }      // [rip + label]

// The general register number `index` (rax rcx rdx rbx rsp rbp rsi rdi r8..r15) at a width of 8, 16, 32 or 64 bits.
inline ZydisRegister gpr_register(unsigned bits, unsigned index) {
    if (bits == 8) return ZydisRegisterEncode(ZYDIS_REGCLASS_GPR8, static_cast<ZyanU8>(index < 4 ? index : index + 4));            // after al..bl come ah..bh
    return ZydisRegisterEncode(bits == 16 ? ZYDIS_REGCLASS_GPR16 : bits == 32 ? ZYDIS_REGCLASS_GPR32 : ZYDIS_REGCLASS_GPR64, static_cast<ZyanU8>(index));
}
inline Operand gpr(unsigned bits, unsigned index) { return reg(gpr_register(bits, index)); }
inline Operand xmm(unsigned index) { return reg(static_cast<ZydisRegister>(ZYDIS_REGISTER_XMM0 + index)); }
inline Operand ymm(unsigned index) { return reg(static_cast<ZydisRegister>(ZYDIS_REGISTER_YMM0 + index)); }

enum Condition : uint8_t { kOverflow, kNoOverflow, kBelow, kNotBelow, kZero, kNotZero, kBelowEqual, kAbove, kSign, kNoSign, kParity, kNoParity, kLess, kNotLess, kLessEqual, kGreater };

class Assembler {
public:
    std::vector<uint8_t> bytes;

    Label label() { places_.push_back(kUnbound); return Label(places_.size() - 1); }
    void bind(Label l) { places_[l] = bytes.size(); }
    Label here() { const Label l = label(); bind(l); return l; }
    size_t place(Label l) const { return places_[l]; }

    // One instruction. False: there is no such form (`encode` tells a test that tries forms); op() stops the program instead.
    bool encode(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands, ZydisInstructionAttributes prefixes = 0) {
        ZydisEncoderRequest q{};
        q.machine_mode = ZYDIS_MACHINE_MODE_LONG_64;
        q.allowed_encodings = static_cast<ZydisEncodableEncoding>(ZYDIS_ENCODABLE_ENCODING_LEGACY | ZYDIS_ENCODABLE_ENCODING_VEX);
        q.mnemonic = mnemonic;
        q.prefixes = prefixes;
        Label label = kNoLabel;
        for (const Operand& o : operands) { q.operands[q.operand_count++] = o.z; if (o.label != kNoLabel) label = o.label; }
        uint8_t code[ZYDIS_MAX_INSTRUCTION_LENGTH];
        ZyanUSize length = sizeof code;
        if (!ZYAN_SUCCESS(ZydisEncoderEncodeInstruction(&q, code, &length))) return false;
        const size_t start = bytes.size();
        bytes.insert(bytes.end(), code, code + length);
        if (label != kNoLabel) {                       // where the displacement is, the decoder knows
            ZydisDecoder decoder;
            ZydisDecodedInstruction info;
            ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
            if (!ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&decoder, nullptr, code, length, &info)) || info.raw.disp.size != 32) return false;
            fixes_.push_back({start + info.raw.disp.offset, start + length, label});
        }
        return true;
    }
    void op(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands = {}, ZydisInstructionAttributes prefixes = 0) {
        if (encode(mnemonic, operands, prefixes)) return;
        std::printf("assembler: there is no such form of %s\n", ZydisMnemonicGetString(mnemonic));
        std::exit(3);
    }
    void jump(Label to) { byte(0xE9); relative(to); }
    void jump_if(Condition c, Label to) { byte(0x0F); byte(uint8_t(0x80 + c)); relative(to); }
    void call(Label to) { byte(0xE8); relative(to); }
    void ret() { byte(0xC3); }

    void byte(uint8_t v) { bytes.push_back(v); }
    void raw(std::initializer_list<uint8_t> v) { bytes.insert(bytes.end(), v); }
    template <class T> void value(T v) { const size_t n = bytes.size(); bytes.resize(n + sizeof v); std::memcpy(bytes.data() + n, &v, sizeof v); }
    void relative_to(Label to, Label base) { offsets_.push_back({bytes.size(), to, base}); value<int32_t>(0); }        // an entry of a jump table: to - base
    void align(size_t to, uint8_t fill = 0xCC) { while (bytes.size() % to) byte(fill); }

    std::vector<uint8_t>& finish() {
        for (const Fix& f : fixes_) put(f.where, places_[f.label] - f.next);
        for (const Offset& o : offsets_) put(o.where, places_[o.to] - places_[o.base]);
        fixes_.clear();
        offsets_.clear();
        return bytes;
    }

private:
    static constexpr size_t kUnbound = ~size_t(0);
    struct Fix { size_t where, next; Label label; };
    struct Offset { size_t where; Label to, base; };
    void relative(Label to) { fixes_.push_back({bytes.size(), bytes.size() + 4, to}); value<int32_t>(0); }
    void put(size_t where, size_t distance) { const int32_t v = static_cast<int32_t>(static_cast<int64_t>(distance)); std::memcpy(bytes.data() + where, &v, 4); }
    std::vector<size_t> places_;
    std::vector<Fix> fixes_;
    std::vector<Offset> offsets_;
};

}  // namespace nue::x64test
