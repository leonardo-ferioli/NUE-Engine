// The assembler of the tests: 32-bit code at a fixed address, with Zydis's encoder. No toolchain and no file of a console is needed.
//
//   Asm a(0x11000);
//   a.label("sum");  a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(esp, 4)});  a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(esp, 8)});  a.ret();
//   a.call("sum");  a.jcc(0x5, "again");  a.raw({0x90});  a.finish();
//
// The encoder picks the shortest form of an instruction; the other encodings of the same one go in with raw().
#pragma once
#include <Zydis/Zydis.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

namespace x86_test {

using Operand = ZydisEncoderOperand;
inline Operand reg(ZydisRegister r) { Operand o{}; o.type = ZYDIS_OPERAND_TYPE_REGISTER; o.reg.value = r; return o; }
inline Operand imm(uint32_t v) { Operand o{}; o.type = ZYDIS_OPERAND_TYPE_IMMEDIATE; o.imm.s = int32_t(v); return o; }
inline Operand mem(const Operand& base, int32_t offset = 0, uint16_t bytes = 4) {
    Operand o{};
    o.type = ZYDIS_OPERAND_TYPE_MEMORY;
    o.mem.base = base.reg.value;
    o.mem.displacement = offset;
    o.mem.size = bytes;
    return o;
}
inline Operand mem_index(const Operand& base, const Operand& index, uint8_t scale, int32_t offset = 0, uint16_t bytes = 4) {
    Operand o = mem(base, offset, bytes);
    o.mem.index = index.reg.value;
    o.mem.scale = scale;
    return o;
}
inline Operand absolute(uint32_t address, uint16_t bytes = 4) { Operand o{}; o.type = ZYDIS_OPERAND_TYPE_MEMORY; o.mem.displacement = int32_t(address); o.mem.size = bytes; return o; }
inline Operand table(uint32_t address, const Operand& index, uint8_t scale = 4, uint16_t bytes = 4) { Operand o = absolute(address, bytes); o.mem.index = index.reg.value; o.mem.scale = scale; return o; }

inline const Operand eax = reg(ZYDIS_REGISTER_EAX), ecx = reg(ZYDIS_REGISTER_ECX), edx = reg(ZYDIS_REGISTER_EDX), ebx = reg(ZYDIS_REGISTER_EBX), esp = reg(ZYDIS_REGISTER_ESP),
                     ebp = reg(ZYDIS_REGISTER_EBP), esi = reg(ZYDIS_REGISTER_ESI), edi = reg(ZYDIS_REGISTER_EDI), ax = reg(ZYDIS_REGISTER_AX), al = reg(ZYDIS_REGISTER_AL),
                     ah = reg(ZYDIS_REGISTER_AH), cl = reg(ZYDIS_REGISTER_CL), dl = reg(ZYDIS_REGISTER_DL), bl = reg(ZYDIS_REGISTER_BL);

class Asm {
public:
    std::vector<uint8_t> out;
    uint32_t base;
    std::map<std::string, uint32_t> labels;

    explicit Asm(uint32_t address) : base(address) {}
    uint32_t here() const { return base + uint32_t(out.size()); }
    uint32_t at(const std::string& name) const {
        const auto l = labels.find(name);
        if (l == labels.end()) { std::fprintf(stderr, "asm: no label %s\n", name.c_str()); std::exit(1); }
        return l->second;
    }
    void label(const std::string& name) { labels[name] = here(); }
    void raw(std::initializer_list<int> bytes) { for (const int b : bytes) out.push_back(uint8_t(b)); }
    void word(uint32_t v) { for (int n = 0; n < 4; ++n) out.push_back(uint8_t(v >> 8 * n)); }
    void text(const char* s) { do out.push_back(uint8_t(*s)); while (*s++); }
    void align(uint32_t to, uint8_t fill = 0xCC) { while (here() % to) out.push_back(fill); }

    void op(ZydisMnemonic m, std::initializer_list<Operand> operands = {}, ZydisInstructionAttributes prefixes = 0) {
        // The encoder wants an immediate extended as the instruction reads it: with its sign from 32 bits, without (mov eax, 0x80000000), from the first operand's size
        // (mov dl, 0x80).
        uint8_t bytes[ZYDIS_MAX_INSTRUCTION_LENGTH];
        const Operand* first = operands.begin();
        const unsigned bits = !operands.size() ? 32 : first->type == ZYDIS_OPERAND_TYPE_REGISTER ? ZydisRegisterGetWidth(ZYDIS_MACHINE_MODE_LEGACY_32, first->reg.value) : first->mem.size * 8u;
        for (int way = 0; way < 3; ++way) {
            ZydisEncoderRequest r;
            std::memset(&r, 0, sizeof(r));
            r.machine_mode = ZYDIS_MACHINE_MODE_LEGACY_32;
            r.mnemonic = m;
            r.prefixes = prefixes;
            for (Operand o : operands) {
                if (o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE) {
                    if (way == 1) o.imm.u = uint32_t(o.imm.s);
                    if (way == 2) o.imm.s = bits == 8 ? int8_t(o.imm.s) : bits == 16 ? int16_t(o.imm.s) : o.imm.s;
                }
                r.operands[r.operand_count++] = o;
            }
            ZyanUSize n = sizeof(bytes);
            if (ZYAN_SUCCESS(ZydisEncoderEncodeInstruction(&r, bytes, &n))) { out.insert(out.end(), bytes, bytes + n); return; }
        }
        std::fprintf(stderr, "asm: the encoder has no form for %s at %08X\n", ZydisMnemonicGetString(m), unsigned(here()));
        std::exit(1);
    }

    // ---- control, always with 32-bit distances
    void call(const std::string& to) { raw({0xE8}); fix(to, true); }
    void jmp(const std::string& to) { raw({0xE9}); fix(to, true); }
    void jcc(int condition, const std::string& to) { raw({0x0F, 0x80 | condition}); fix(to, true); }       // the low bits of the opcode: 2 b, 3 nb, 4 z, 5 nz, 12 l ...
    void call_slot(uint32_t address) { raw({0xFF, 0x15}); word(address); }                                 // call dword ptr [address]: an import
    void ret(int bytes = 0) { if (bytes) raw({0xC2, bytes & 255, bytes >> 8}); else raw({0xC3}); }
    void push(uint32_t v) { raw({0x68}); word(v); }
    void push(const Operand& r) { op(ZYDIS_MNEMONIC_PUSH, {r}); }
    void push_label(const std::string& name) { raw({0x68}); fix(name, false); }
    void address(const std::string& name) { fix(name, false); }                                             // a word of data: jump tables, vtables

    const std::vector<uint8_t>& finish() {
        for (const Fix& f : fixes_) {
            const uint32_t v = f.relative ? at(f.to) - (base + uint32_t(f.at) + 4) : at(f.to);
            std::memcpy(&out[f.at], &v, 4);
        }
        fixes_.clear();
        return out;
    }

private:
    struct Fix { size_t at; std::string to; bool relative; };
    void fix(const std::string& to, bool relative) { fixes_.push_back({out.size(), to, relative}); word(0); }
    std::vector<Fix> fixes_;
};

}  // namespace x86_test
