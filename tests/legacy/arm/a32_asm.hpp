// A small assembler for the guests of the tests: 32-bit ARM and Thumb, into bytes at an address, with labels. test_a32_decode_asm.cpp reads every encoding back and builds
// guests whose words clang gave. What does not fit an instruction throws: a constant, an offset, a label out of reach. ARMv4T and ARMv5TE; the rest goes in with word().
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

enum class Mem : uint32_t { LDR, STR, LDRB, STRB, LDRH, STRH, LDRSB, LDRSH, LDRD, STRD };
enum class At : uint32_t { Offset, Pre, Post };                     // [rn, #4]   [rn, #4]!   [rn], #4
enum class Block : uint32_t { DA, IA, DB, IB };
enum class Long : uint32_t { UMULL, UMLAL, SMULL, SMLAL };
enum class Sat : uint32_t { QADD, QSUB, QDADD, QDSUB };
enum class Alu : uint32_t { AND, EOR, LSL, LSR, ASR, ADC, SBC, ROR, TST, NEG, CMP, CMN, ORR, MUL, BIC, MVN };         // Thumb, two registers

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
    void pool() {                                                                                   // the constants of ldr_value and t_ldr_value; finish() places what is left
        if (values_.empty()) return;
        align(4);
        for (const uint32_t v : values_) { label(value_name(v)); word(v); }
        values_.clear();
        ++pools_;
    }

    // ---- ARM
    void dp(DataOp op, uint32_t rd, uint32_t rn, Operand2 o, bool s = false, Cond c = AL) { word(c << 28 | op << 21 | uint32_t(s || (op >= TST && op <= CMN)) << 20 | rn << 16 | rd << 12 | o.bits); }
    void mov(uint32_t rd, Operand2 o, Cond c = AL) { dp(MOV, rd, 0, o, false, c); }
    void add(uint32_t rd, uint32_t rn, Operand2 o) { dp(ADD, rd, rn, o); }
    void sub(uint32_t rd, uint32_t rn, Operand2 o) { dp(SUB, rd, rn, o); }
    void subs(uint32_t rd, uint32_t rn, Operand2 o) { dp(SUB, rd, rn, o, true); }
    void orr(uint32_t rd, uint32_t rn, Operand2 o) { dp(ORR, rd, rn, o); }
    void and_(uint32_t rd, uint32_t rn, Operand2 o) { dp(AND, rd, rn, o); }
    void cmp(uint32_t rn, Operand2 o) { dp(CMP, 0, rn, o); }
    void tst(uint32_t rn, Operand2 o) { dp(TST, 0, rn, o); }
    void adr(uint32_t rd, const std::string& at, uint32_t add = 0) { fix(at, Address, add); word(0xE00F0000 | rd << 12); }      // add 1 for a Thumb function
    void nop() { mov(0, reg(0)); }
    void b(const std::string& to, Cond c = AL) { fix(to, Branch, 0); word(c << 28 | 0x0A000000); }
    void bl(const std::string& to, Cond c = AL) { fix(to, Branch, 0); word(c << 28 | 0x0B000000); }
    void blx(const std::string& to) { fix(to, BranchThumb, 0); word(0xFA000000); }                  // to Thumb (v5te)
    void bx(uint32_t rm, Cond c = AL) { word(c << 28 | 0x012FFF10 | rm); }
    void blx_reg(uint32_t rm, Cond c = AL) { word(c << 28 | 0x012FFF30 | rm); }
    void ldr_lit(uint32_t rd, const std::string& at) { fix(at, Literal, 0); word(0xE51F0000 | rd << 12); }
    void ldr_value(uint32_t rd, uint32_t v) { want(v); ldr_lit(rd, value_name(v)); }               // ldr rd, =v
    void mem(Mem op, uint32_t rd, uint32_t rn, int32_t offset, At at = At::Offset, Cond c = AL) {
        const uint32_t up = offset >= 0, n = uint32_t(up ? offset : -offset);
        need(n < (halfword(op) ? 256u : 4096u), "offset");
        word(c << 28 | transfer(op) | indexing(at) | up << 23 | rn << 16 | rd << 12 | (halfword(op) ? 1u << 22 | (n & 0xF0) << 4 | (n & 15) : n));
    }
    void mem(Mem op, uint32_t rd, uint32_t rn, Operand2 rm, At at = At::Offset, bool up = true, Cond c = AL) {      // reg(2), and for words and bytes reg(2, LSL, 3)
        need(!(rm.bits >> (halfword(op) ? 4 : 25)) && !(rm.bits & 0x10), "offset register");
        word(c << 28 | transfer(op) | indexing(at) | uint32_t(up) << 23 | rn << 16 | rd << 12 | (halfword(op) ? 0 : 1u << 25) | rm.bits);
    }
    void ldm(uint32_t rn, uint32_t list, Block m = Block::IA, bool back = false, bool user = false, Cond c = AL) { block(true, rn, list, m, back, user, c); }
    void stm(uint32_t rn, uint32_t list, Block m = Block::IA, bool back = false, bool user = false, Cond c = AL) { block(false, rn, list, m, back, user, c); }
    void ldr(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5900000 | rn << 16 | rd << 12 | offset); }
    void str(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5800000 | rn << 16 | rd << 12 | offset); }
    void ldrb(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5D00000 | rn << 16 | rd << 12 | offset); }
    void strb(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE5C00000 | rn << 16 | rd << 12 | offset); }
    void ldrh(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE1D000B0 | rn << 16 | rd << 12 | (offset & 0xF0) << 4 | (offset & 15)); }
    void strh(uint32_t rd, uint32_t rn, uint32_t offset = 0) { word(0xE1C000B0 | rn << 16 | rd << 12 | (offset & 0xF0) << 4 | (offset & 15)); }
    void push(uint32_t list) { word(0xE92D0000 | list); }
    void pop(uint32_t list) { word(0xE8BD0000 | list); }
    void mul(uint32_t rd, uint32_t rm, uint32_t rs, bool s = false) { word(0xE0000090 | uint32_t(s) << 20 | rd << 16 | rs << 8 | rm); }
    void mla(uint32_t rd, uint32_t rm, uint32_t rs, uint32_t rn, bool s = false) { word(0xE0200090 | uint32_t(s) << 20 | rd << 16 | rn << 12 | rs << 8 | rm); }
    void mull(Long op, uint32_t low, uint32_t high, uint32_t rm, uint32_t rs, bool s = false) { word(0xE0800090 | uint32_t(op) << 21 | uint32_t(s) << 20 | high << 16 | low << 12 | rs << 8 | rm); }
    void swp(uint32_t rd, uint32_t rm, uint32_t rn, bool byte = false) { word(0xE1000090 | uint32_t(byte) << 22 | rn << 16 | rd << 12 | rm); }
    void svc(uint32_t n) { word(0xEF000000 | n); }
    void mrs(uint32_t rd, bool saved = false) { word(0xE10F0000 | uint32_t(saved) << 22 | rd << 12); }
    void msr(uint32_t fields, uint32_t rm, bool saved = false) { word(0xE120F000 | uint32_t(saved) << 22 | fields << 16 | rm); }    // fields: 1 control, 2 x, 4 s, 8 flags
    void msr(uint32_t fields, Operand2 v, bool saved = false) { word(0xE120F000 | uint32_t(saved) << 22 | fields << 16 | v.bits); }
    void msr_control(uint32_t v) { word(0xE321F000 | v); }                                          // msr cpsr_c, #v
    void mrc(uint32_t rd, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { word(0xEE100010 | op1 << 21 | crn << 16 | rd << 12 | cp << 8 | op2 << 5 | crm); }
    void mcr(uint32_t rd, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) { word(0xEE000010 | op1 << 21 | crn << 16 | rd << 12 | cp << 8 | op2 << 5 | crm); }

    // ---- ARM, from the ARMv5TE on. x and y: the upper half of rm and of rs
    void clz(uint32_t rd, uint32_t rm) { word(0xE16F0F10 | rd << 12 | rm); }
    void saturate(Sat op, uint32_t rd, uint32_t rm, uint32_t rn) { word(0xE1000050 | uint32_t(op) << 21 | rn << 16 | rd << 12 | rm); }
    void smla(bool x, bool y, uint32_t rd, uint32_t rm, uint32_t rs, uint32_t rn) { word(0xE1000080 | halves(x, y) | rd << 16 | rn << 12 | rs << 8 | rm); }
    void smul(bool x, bool y, uint32_t rd, uint32_t rm, uint32_t rs) { word(0xE1600080 | halves(x, y) | rd << 16 | rs << 8 | rm); }
    void smlaw(bool y, uint32_t rd, uint32_t rm, uint32_t rs, uint32_t rn) { word(0xE1200080 | halves(false, y) | rd << 16 | rn << 12 | rs << 8 | rm); }
    void smulw(bool y, uint32_t rd, uint32_t rm, uint32_t rs) { word(0xE12000A0 | halves(false, y) | rd << 16 | rs << 8 | rm); }
    void smlal(bool x, bool y, uint32_t low, uint32_t high, uint32_t rm, uint32_t rs) { word(0xE1400080 | halves(x, y) | high << 16 | low << 12 | rs << 8 | rm); }
    void bkpt(uint32_t n) { word(0xE1200070 | (n & 0xFFF0) << 4 | (n & 15)); }
    void pld(uint32_t rn, uint32_t offset = 0) { word(0xF5D0F000 | rn << 16 | offset); }
    void mcrr(uint32_t rd, uint32_t rd2, uint32_t cp, uint32_t op1, uint32_t crm) { word(0xEC400000 | rd2 << 16 | rd << 12 | cp << 8 | op1 << 4 | crm); }
    void mrrc(uint32_t rd, uint32_t rd2, uint32_t cp, uint32_t op1, uint32_t crm) { word(0xEC500000 | rd2 << 16 | rd << 12 | cp << 8 | op1 << 4 | crm); }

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
    void t_cmp(uint32_t rn, uint32_t v) { half(0x2800 | rn << 8 | v); }
    void t_lsr(uint32_t rd, uint32_t rm, uint32_t n) { half(0x0800 | (n & 31) << 6 | rm << 3 | rd); }            // 1 to 32
    void t_asr(uint32_t rd, uint32_t rm, uint32_t n) { half(0x1000 | (n & 31) << 6 | rm << 3 | rd); }
    void t_sub3(uint32_t rd, uint32_t rn, uint32_t rm) { half(0x1A00 | rm << 6 | rn << 3 | rd); }
    void t_add3i(uint32_t rd, uint32_t rn, uint32_t v) { need(v < 8, "constant"); half(0x1C00 | v << 6 | rn << 3 | rd); }
    void t_sub3i(uint32_t rd, uint32_t rn, uint32_t v) { need(v < 8, "constant"); half(0x1E00 | v << 6 | rn << 3 | rd); }
    void t_alu(Alu op, uint32_t rd, uint32_t rm) { half(0x4000 | uint32_t(op) << 6 | rm << 3 | rd); }
    void t_add_any(uint32_t rd, uint32_t rm) { half(0x4400 | any(rd, rm)); }                                       // every register, no flags
    void t_cmp_any(uint32_t rn, uint32_t rm) { half(0x4500 | any(rn, rm)); }
    void t_mov_any(uint32_t rd, uint32_t rm) { half(0x4600 | any(rd, rm)); }
    void t_ldr_lit(uint32_t rd, const std::string& at) { fix(at, ThumbLiteral, 0); half(0x4800 | rd << 8); }
    void t_ldr_value(uint32_t rd, uint32_t v) { want(v); t_ldr_lit(rd, value_name(v)); }                           // ldr rd, =v
    void t_adr(uint32_t rd, const std::string& at) { fix(at, ThumbLiteral, 0); half(0xA000 | rd << 8); }
    void t_mem(Mem op, uint32_t rd, uint32_t rn, uint32_t offset = 0) {
        const uint32_t scale = op == Mem::LDR || op == Mem::STR ? 2 : halfword(op) ? 1 : 0;
        need(op <= Mem::STRH && !(offset & ((1u << scale) - 1)) && offset >> scale < 32, "offset");
        static constexpr uint32_t kOps[] = {0x6800, 0x6000, 0x7800, 0x7000, 0x8800, 0x8000};
        half(kOps[uint32_t(op)] | (offset >> scale) << 6 | rn << 3 | rd);
    }
    void t_mem(Mem op, uint32_t rd, uint32_t rn, Operand2 rm) {                                                    // reg(2)
        need(op <= Mem::LDRSH && rm.bits < 8, "offset register");
        static constexpr uint32_t kOps[] = {0x5800, 0x5000, 0x5C00, 0x5400, 0x5A00, 0x5200, 0x5600, 0x5E00};
        half(kOps[uint32_t(op)] | rm.bits << 6 | rn << 3 | rd);
    }
    void t_ldr_sp(uint32_t rd, uint32_t offset) { half(0x9800 | rd << 8 | words(offset, 256)); }
    void t_str_sp(uint32_t rd, uint32_t offset) { half(0x9000 | rd << 8 | words(offset, 256)); }
    void t_add_from_sp(uint32_t rd, uint32_t v) { half(0xA800 | rd << 8 | words(v, 256)); }                        // add rd, sp, #v
    void t_add_sp(int32_t v) { half(0xB000 | uint32_t(v < 0) << 7 | words(uint32_t(v < 0 ? -v : v), 128)); }       // sp itself
    void t_ldm(uint32_t rn, uint32_t list) { half(0xC800 | rn << 8 | list); }                                      // rn!, unless it is in the list
    void t_stm(uint32_t rn, uint32_t list) { half(0xC000 | rn << 8 | list); }
    void t_blx(const std::string& to) { fix(to, ThumbCallArm, 0); half(0xF000); half(0xE800); }                    // to ARM (v5te)
    void t_blx_reg(uint32_t rm) { half(0x4780 | rm << 3); }                                                       // (v5te)
    void t_bkpt(uint32_t n) { half(0xBE00 | n); }                                                                 // (v5te)

    std::vector<uint8_t> finish() {
        pool();
        for (const Fix& f : fixes_) {
            const uint32_t to = address(f.name) + f.add, at = base_ + f.at;
            const int32_t arm = int32_t(to - at - 8), thumb = int32_t(to - at - 4), aligned = int32_t(to - ((at + 4) & ~3u));       // from what pc reads as
            const auto reach = [&](int32_t distance, int32_t limit) { need(distance >= -limit && distance < limit, "reach of " + f.name); };
            switch (f.kind) {
                case Word: patch(f.at, 4, to); break;
                case Branch: reach(arm, 1 << 25); patch(f.at, 4, uint32_t(arm) >> 2 & 0xFFFFFF); break;
                case BranchThumb: reach(arm, 1 << 25); patch(f.at, 4, (uint32_t(arm) >> 2 & 0xFFFFFF) | (uint32_t(arm) >> 1 & 1) << 24); break;
                case Literal: reach(arm, 4096); patch(f.at, 4, arm < 0 ? uint32_t(-arm) : 1u << 23 | uint32_t(arm)); break;
                case Address: patch(f.at, 4, arm < 0 ? SUB << 21 | imm(uint32_t(-arm)).bits : ADD << 21 | imm(uint32_t(arm)).bits); break;
                case ThumbCond: reach(thumb, 256); patch(f.at, 2, uint32_t(thumb) >> 1 & 0xFF); break;
                case ThumbBranch: reach(thumb, 2048); patch(f.at, 2, uint32_t(thumb) >> 1 & 0x7FF); break;
                case ThumbCall: reach(thumb, 1 << 22); patch(f.at, 2, uint32_t(thumb) >> 12 & 0x7FF); patch(f.at + 2, 2, uint32_t(thumb) >> 1 & 0x7FF); break;
                case ThumbCallArm: reach(aligned, 1 << 22); patch(f.at, 2, uint32_t(aligned) >> 12 & 0x7FF); patch(f.at + 2, 2, uint32_t(aligned) >> 1 & 0x7FF); break;
                case ThumbLiteral: need(aligned >= 0 && !(aligned & 3) && aligned < 1024, "reach of " + f.name); patch(f.at, 2, uint32_t(aligned) >> 2); break;
            }
        }
        fixes_.clear();
        return bytes_;
    }
private:
    enum Kind { Word, Branch, BranchThumb, Literal, Address, ThumbCond, ThumbBranch, ThumbCall, ThumbCallArm, ThumbLiteral };
    struct Fix { std::string name; Kind kind; uint32_t at, add; };
    static void need(bool fits, const std::string& what) { if (!fits) throw std::runtime_error("does not fit: " + what); }
    static bool halfword(Mem op) { return op >= Mem::LDRH; }
    static uint32_t transfer(Mem op) {                              // without the indexing. Halfwords and pairs with their bits 7 to 4
        static constexpr uint32_t kOps[] = {0x04100000, 0x04000000, 0x04500000, 0x04400000, 0x001000B0, 0x000000B0, 0x001000D0, 0x001000F0, 0x000000D0, 0x000000F0};
        return kOps[uint32_t(op)];
    }
    static uint32_t indexing(At at) { return at == At::Offset ? 1u << 24 : at == At::Pre ? 1u << 24 | 1u << 21 : 0; }
    static uint32_t halves(bool x, bool y) { return uint32_t(x) << 5 | uint32_t(y) << 6; }
    static uint32_t any(uint32_t rd, uint32_t rm) { return (rd & 8) << 4 | rm << 3 | (rd & 7); }
    static uint32_t words(uint32_t offset, uint32_t limit) { need(!(offset & 3) && offset / 4 < limit, "offset"); return offset / 4; }
    void block(bool load, uint32_t rn, uint32_t list, Block m, bool back, bool user, Cond c) {
        word(c << 28 | 0x08000000 | uint32_t(m) << 23 | uint32_t(user) << 22 | uint32_t(back) << 21 | uint32_t(load) << 20 | rn << 16 | list);
    }
    std::string value_name(uint32_t v) const { return "=" + std::to_string(v) + " of pool " + std::to_string(pools_); }
    void want(uint32_t v) { for (const uint32_t w : values_) if (w == v) return; values_.push_back(v); }
    void fix(const std::string& name, Kind kind, uint32_t add) { fixes_.push_back({name, kind, uint32_t(bytes_.size()), add}); }
    void patch(uint32_t at, uint32_t bytes, uint32_t v) { for (uint32_t i = 0; i < bytes; ++i) bytes_[at + i] = uint8_t(bytes_[at + i] | v >> (8 * i)); }
    uint32_t base_;
    std::vector<uint8_t> bytes_;
    std::map<std::string, uint32_t> labels_;
    std::vector<Fix> fixes_;
    std::vector<uint32_t> values_;
    uint32_t pools_ = 0;
};

}  // namespace arm_test
