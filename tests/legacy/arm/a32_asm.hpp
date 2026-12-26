// A small assembler for the guests of the tests: 32-bit ARM and Thumb, into bytes at an address, with labels. Every encoding was read back with llvm-objdump when it
// came in (research notes) or is checked by test_a32_decode.cpp. Add what a guest needs.
#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace arm_test {

enum Cond : uint32_t { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL };
enum DataOp : uint32_t { AND, EOR, SUB, RSB, ADD, ADC, SBC, RSC, TST, TEQ, CMP, CMN, ORR, MOV, BIC, MVN };
enum Shifts : uint32_t { LSL, LSR, ASR, ROR };

struct Operand2 { uint32_t bits; };
inline Operand2 imm(uint32_t v) {                                   // the first rotation that gives it
    for (uint32_t turn = 0; turn < 32; turn += 2) if (const uint32_t r = turn ? v << turn | v >> (32 - turn) : v; r < 256) return {1u << 25 | (turn / 2) << 8 | r};
    throw std::runtime_error("no such immediate");
}
inline Operand2 reg(uint32_t rm, Shifts s = LSL, uint32_t n = 0) { return {(n & 31) << 7 | s << 5 | rm}; }
inline Operand2 by(uint32_t rm, Shifts s, uint32_t rs) { return {rs << 8 | s << 5 | 0x10 | rm}; }

class A32Asm {
public:
    explicit A32Asm(uint32_t base) : base_(base) {}
    uint32_t here() const { return base_ + uint32_t(bytes_.size()); }
    void label(const std::string& name) { labels_[name] = here(); }
    uint32_t address(const std::string& name) const { const auto it = labels_.find(name); if (it == labels_.end()) throw std::runtime_error("no label " + name); return it->second; }
    void word(uint32_t v) { for (int i = 0; i < 4; ++i) bytes_.push_back(uint8_t(v >> (8 * i))); }
    void half(uint32_t v) { for (int i = 0; i < 2; ++i) bytes_.push_back(uint8_t(v >> (8 * i))); }
    void align(uint32_t n) { while (here() % n) bytes_.push_back(0); }
    void word_of(const std::string& name, uint32_t add = 0) { fix(name, Word, add); word(0); }     // add 1 for a Thumb function

    // ---- ARM
    void dp(DataOp op, uint32_t rd, uint32_t rn, Operand2 o, bool s = false, Cond c = AL) { word(c << 28 | op << 21 | uint32_t(s || (op >= TST && op <= CMN)) << 20 | rn << 16 | rd << 12 | o.bits); }
    void mov(uint32_t rd, Operand2 o, Cond c = AL) { dp(MOV, rd, 0, o, false, c); }
    void add(uint32_t rd, uint32_t rn, Operand2 o) { dp(ADD, rd, rn, o); }
    void sub(uint32_t rd, uint32_t rn, Operand2 o) { dp(SUB, rd, rn, o); }
    void cmp(uint32_t rn, Operand2 o) { dp(CMP, 0, rn, o); }
    void b(const std::string& to, Cond c = AL) { fix(to, Branch, 0); word(c << 28 | 0x0A000000); }
    void bl(const std::string& to, Cond c = AL) { fix(to, Branch, 0); word(c << 28 | 0x0B000000); }
    void blx(const std::string& to) { fix(to, BranchThumb, 0); word(0xFA000000); }                  // to Thumb (v5te)
    void bx(uint32_t rm, Cond c = AL) { word(c << 28 | 0x012FFF10 | rm); }
    void blx_reg(uint32_t rm) { word(0xE12FFF30 | rm); }
    void ldr_lit(uint32_t rd, const std::string& at) { fix(at, Literal, 0); word(0xE59F0000 | rd << 12); }
    void ldr(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5900000 | rn << 16 | rd << 12 | offset); }
    void str(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5800000 | rn << 16 | rd << 12 | offset); }
    void ldrb(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5D00000 | rn << 16 | rd << 12 | offset); }
    void strb(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5C00000 | rn << 16 | rd << 12 | offset); }
    void ldrh(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE1D000B0 | rn << 16 | rd << 12 | (offset & 0xF0) << 4 | (offset & 15)); }
    void strh(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE1C000B0 | rn << 16 | rd << 12 | (offset & 0xF0) << 4 | (offset & 15)); }
    void push(uint32_t list) { word(0xE92D0000 | list); }
    void pop(uint32_t list) { word(0xE8BD0000 | list); }
    void mul(uint32_t rd, uint32_t rm, uint32_t rs) { word(0xE0000090 | rd << 16 | rs << 8 | rm); }
    void svc(uint32_t n) { word(0xEF000000 | n); }
    void mrs(uint32_t rd) { word(0xE10F0000 | rd << 12); }
    void msr_control(uint32_t v) { word(0xE321F000 | v); }                                          // msr cpsr_c, #v
    void mrc(uint32_t rd, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { word(0xEE100010 | op1 << 21 | crn << 16 | rd << 12 | cp << 8 | op2 << 5 | crm); }
    void mcr(uint32_t rd, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { word(0xEE000010 | op1 << 21 | crn << 16 | rd << 12 | cp << 8 | op2 << 5 | crm); }

    // ---- Thumb
    void t_mov(uint32_t rd, uint32_t v) { half(0x2000 | rd << 8 | v); }
    void t_add(uint32_t rd, uint32_t v) { half(0x3000 | rd << 8 | v); }
    void t_sub(uint32_t rd, uint32_t v) { half(0x3800 | rd << 8 | v); }
    void t_add3(uint32_t rd, uint32_t rn, uint32_t rm) { half(0x1800 | rm << 6 | rn << 3 | rd); }
    void t_lsl(uint32_t rd, uint32_t rm, uint32_t n) { half(n << 6 | rm << 3 | rd); }
    void t_ldr(uint32_t rd, uint32_t rn, uint32_t offset = 0) { half(0x6800 | (offset / 4) << 6 | rn << 3 | rd); }
    void t_str(uint32_t rd, uint32_t rn, uint32_t offset = 0) { half(0x6000 | (offset / 4) << 6 | rn << 3 | rd); }
    void t_push(uint32_t list, bool lr) { half(0xB400 | uint32_t(lr) << 8 | list); }
    void t_pop(uint32_t list, bool pc) { half(0xBC00 | uint32_t(pc) << 8 | list); }
    void t_b(const std::string& to, Cond c) { fix(to, ThumbCond, 0); half(0xD000 | c << 8); }
    void t_b(const std::string& to) { fix(to, ThumbBranch, 0); half(0xE000); }
    void t_bl(const std::string& to) { fix(to, ThumbCall, 0); half(0xF000); half(0xF800); }
    void t_bx(uint32_t rm) { half(0x4700 | rm << 3); }
    void t_svc(uint32_t n) { half(0xDF00 | n); }

    std::vector<uint8_t> finish() {
        for (const Fix& f : fixes_) {
            const uint32_t to = address(f.name), at = base_ + f.at;
            switch (f.kind) {
                case Word: patch(f.at, 4, to + f.add); break;
                case Branch: patch(f.at, 4, (to - at - 8) >> 2 & 0xFFFFFF); break;
                case BranchThumb: patch(f.at, 4, ((to - at - 8) >> 2 & 0xFFFFFF) | ((to - at - 8) >> 1 & 1) << 24); break;
                case Literal: patch(f.at, 4, to - at - 8); break;
                case ThumbCond: patch(f.at, 2, (to - at - 4) >> 1 & 0xFF); break;
                case ThumbBranch: patch(f.at, 2, (to - at - 4) >> 1 & 0x7FF); break;
                case ThumbCall: patch(f.at, 2, (to - at - 4) >> 12 & 0x7FF); patch(f.at + 2, 2, (to - at - 4) >> 1 & 0x7FF); break;
            }
        }
        fixes_.clear();
        return bytes_;
    }
private:
    enum Kind { Word, Branch, BranchThumb, Literal, ThumbCond, ThumbBranch, ThumbCall };
    struct Fix { std::string name; Kind kind; uint32_t at, add; };
    void fix(const std::string& name, Kind kind, uint32_t add) { fixes_.push_back({name, kind, uint32_t(bytes_.size()), add}); }
    void patch(uint32_t at, uint32_t bytes, uint32_t v) { for (uint32_t i = 0; i < bytes; ++i) bytes_[at + i] = uint8_t(bytes_[at + i] | v >> (8 * i)); }
    uint32_t base_;
    std::vector<uint8_t> bytes_;
    std::map<std::string, uint32_t> labels_;
    std::vector<Fix> fixes_;
};

}  // namespace arm_test
