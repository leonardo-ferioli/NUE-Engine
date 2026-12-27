// A SuperH assembler for tests: guests are written in C++, so the repository holds no binary and nothing needs a toolchain. Every function appends one instruction (literal() one, and four bytes to the pool);
// labels may be used before they are bound. A delayed jump does NOT get its slot by itself: write the instruction that goes there, or nop().
//
//   Assembler a(0x8C010000, Profile::sh4);
//   a.function("sum");                                       a symbol
//   auto loop = a.label();
//   a.mov(0, r0);
//   a.bind(loop);
//   a.load_inc(32, r4, r1);  a.dt(r5);  a.bf_s(loop);  a.add(r1, r0);          the add is the slot
//   a.rts();  a.nop();
//   a.pool();                                                writes the literals that are waiting: after an unconditional jump, before a load is too far away (1020 bytes)
//   Program p = a.program("sum");
//
// Operands come in the order the assembler language has them: source, destination. Any row of the table: a.op(Op::fmac, n, m).
#pragma once

#include "isa/isa.hpp"
#include "nue_legacy/machine/endian.hpp"
#include "nue_legacy/sh/program.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace nue::legacy::sh::test {

using isa::Op;
enum Reg : uint8_t { r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14, r15 };

class Assembler {
public:
    struct Label { int id = -1; };

    explicit Assembler(uint32_t address, Profile profile) : address_(address), profile_(profile), big_(big_endian(profile)) {}

    uint32_t begin() const { return address_; }
    uint32_t here() const { return address_ + uint32_t(bytes_.size()); }          // of the next instruction
    Label label() { labels_.push_back(kUnbound); return Label{int(labels_.size()) - 1}; }
    void bind(Label l) { labels_[size_t(l.id)] = here(); }
    Label bound() { const Label l = label(); bind(l); return l; }
    uint32_t address_of(Label l) const { return labels_[size_t(l.id)]; }           // once it is bound
    // The next instruction begins a function of this name.
    uint32_t function(const std::string& name) { functions_.push_back({name, 0, here(), 0}); return here(); }

    // ---- words
    void half(uint16_t v) { bytes_.resize(bytes_.size() + 2); put_half(uint32_t(bytes_.size()) - 2, v); }
    void word(uint32_t v) { align(4); bytes_.resize(bytes_.size() + 4); put_word(uint32_t(bytes_.size()) - 4, v); }
    void byte(uint8_t v) { bytes_.push_back(v); }
    void align(uint32_t n) { while ((here() & (n - 1)) != 0) { if (bytes_.size() & 1) byte(0); else half(0x0009); } }
    void address(Label l) { align(4); fixes_.push_back({uint32_t(bytes_.size()), l.id, -1, Fix::word}); word(0); }      // the address of a label, as data: an entry of a table
    void distance(Label to, uint32_t from) { fixes_.push_back({uint32_t(bytes_.size()), to.id, int64_t(from), Fix::half_distance}); half(0); }      // to - from in 16 bits: an entry of a `braf` table

    // Any instruction, by the names of the table and the fields of its pattern.
    void op(Op o, unsigned n = 0, unsigned m = 0, unsigned raw = 0) {
        const uint16_t w = isa::encode(o, n, m, raw);
        if (w == 0xFFFF) { std::printf("assembler: a field of %s does not fit (%u, %u, %u)\n", isa::row(o).name, n, m, raw); std::exit(1); }
        half(w);
    }

    // ---- moves
    void nop() { op(Op::nop); }
    void mov(int value, Reg n) { op(Op::mov_imm, n, 0, uint8_t(value)); }                    // -128 to 127
    void mov(Reg m, Reg n) { op(Op::mov_reg, n, m); }
    // bits: 8, 16 or 32
    void load(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_load, Op::mov_w_load, Op::mov_l_load), n, m); }                       // mov.x @Rm,Rn
    void store(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_store, Op::mov_w_store, Op::mov_l_store), n, m); }                   // mov.x Rm,@Rn
    void load_inc(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_load_inc, Op::mov_w_load_inc, Op::mov_l_load_inc), n, m); }       // mov.x @Rm+,Rn
    void store_dec(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_store_dec, Op::mov_w_store_dec, Op::mov_l_store_dec), n, m); }   // mov.x Rm,@-Rn
    void load_r0(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_load_r0, Op::mov_w_load_r0, Op::mov_l_load_r0), n, m); }           // mov.x @(r0,Rm),Rn
    void store_r0(unsigned bits, Reg m, Reg n) { op(pick(bits, Op::mov_b_store_r0, Op::mov_w_store_r0, Op::mov_l_store_r0), n, m); }       // mov.x Rm,@(r0,Rn)
    void load_disp(uint32_t disp, Reg m, Reg n) { op(Op::mov_l_load_disp, n, m, disp / 4); }                                               // mov.l @(disp,Rm),Rn
    void store_disp(Reg m, uint32_t disp, Reg n) { op(Op::mov_l_store_disp, n, m, disp / 4); }                                             // mov.l Rm,@(disp,Rn)
    void literal(uint32_t value, Reg n) { wait(Op::mov_l_pc, n, -1, value); }                // mov.l value,Rn from the pool
    void literal(Label l, Reg n) { wait(Op::mov_l_pc, n, l.id, 0); }
    void mova(Label l) { fixes_.push_back({uint32_t(bytes_.size()), l.id, -1, Fix::pc4}); half(isa::encode(Op::mova)); }          // the label must be on a multiple of four

    // ---- arithmetic
    void add(int value, Reg n) { op(Op::add_imm, n, 0, uint8_t(value)); }
    void add(Reg m, Reg n) { op(Op::add, n, m); }
    void sub(Reg m, Reg n) { op(Op::sub, n, m); }
    void cmp_eq(Reg m, Reg n) { op(Op::cmp_eq, n, m); }
    void cmp_eq(int value) { op(Op::cmp_eq_imm, 0, 0, uint8_t(value)); }                     // with r0
    void cmp_hs(Reg m, Reg n) { op(Op::cmp_hs, n, m); }
    void cmp_hi(Reg m, Reg n) { op(Op::cmp_hi, n, m); }
    void cmp_ge(Reg m, Reg n) { op(Op::cmp_ge, n, m); }
    void tst(Reg m, Reg n) { op(Op::tst, n, m); }
    void tst(unsigned value) { op(Op::tst_imm, 0, 0, value); }                               // with r0
    void dt(Reg n) { op(Op::dt, n); }
    void shll(Reg n) { op(Op::shll, n); }
    void shll2(Reg n) { op(Op::shll2, n); }

    // ---- control
    void bt(Label l) { branch(Op::bt, l); }
    void bf(Label l) { branch(Op::bf, l); }
    void bt_s(Label l) { branch(Op::bt_s, l); }
    void bf_s(Label l) { branch(Op::bf_s, l); }
    void bra(Label l) { branch(Op::bra, l); }
    void bsr(Label l) { branch(Op::bsr, l); }
    void braf(Reg m) { op(Op::braf, 0, m); }
    void jmp(Reg m) { op(Op::jmp, 0, m); }
    void jsr(Reg m) { op(Op::jsr, 0, m); }
    void rts() { op(Op::rts); }
    void rte() { op(Op::rte); }
    void push_pr() { op(Op::sts_l_pr, r15); }                                                // sts.l pr,@-r15
    void pop_pr() { op(Op::lds_l_pr, 0, r15); }                                              // lds.l @r15+,pr
    void push(Reg m) { store_dec(32, m, r15); }
    void pop(Reg n) { load_inc(32, r15, n); }

    // The literals that wait, on a multiple of four.
    void pool() {
        if (waiting_.empty()) return;
        align(4);
        std::vector<Wait> now;
        now.swap(waiting_);
        for (const Wait& w : now) {
            const Label l = bound();
            fixes_.push_back({w.at, l.id, -1, Fix::pc4});
            if (w.label >= 0) address(Label{w.label}); else word(w.value);
        }
    }

    const std::vector<uint8_t>& bytes() { finish(); return bytes_; }
    // One section, `name`, resident, with the functions named so far. The first one is the entry point.
    Program program(const std::string& name) {
        finish();
        Program p;
        p.profile = profile_;
        p.name = name;
        p.entry = functions_.empty() ? address_ : functions_[0].address;
        p.sections.push_back({name, address_, bytes_, true, true, {}});
        p.functions = functions_;
        return p;
    }

private:
    static constexpr uint32_t kUnbound = 0xFFFFFFFFu;
    struct Fix { uint32_t at; int label; int64_t from; enum Kind : uint8_t { branch8, branch12, pc4, word, half_distance } kind; };
    struct Wait { uint32_t at; int label; uint32_t value; };

    static Op pick(unsigned bits, Op b, Op w, Op l) { return bits == 8 ? b : bits == 16 ? w : l; }
    void put_half(uint32_t at, uint16_t v) { if (big_) machine::store_be(bytes_.data() + at, v); else machine::store_le(bytes_.data() + at, v); }
    void put_word(uint32_t at, uint32_t v) { if (big_) machine::store_be(bytes_.data() + at, v); else machine::store_le(bytes_.data() + at, v); }
    uint16_t get_half(uint32_t at) const { return big_ ? machine::load_be<uint16_t>(bytes_.data() + at) : machine::load_le<uint16_t>(bytes_.data() + at); }
    void branch(Op o, Label l) { fixes_.push_back({uint32_t(bytes_.size()), l.id, -1, o == Op::bra || o == Op::bsr ? Fix::branch12 : Fix::branch8}); half(isa::encode(o)); }
    void wait(Op o, Reg n, int label, uint32_t value) { waiting_.push_back({uint32_t(bytes_.size()), label, value}); half(isa::encode(o, n)); }
    [[noreturn]] static void fail(const char* what, uint32_t address) { std::printf("assembler: %s at %08X\n", what, address); std::exit(1); }

    void finish() {
        if (!waiting_.empty()) pool();
        for (const Fix& f : fixes_) {
            const uint32_t target = labels_[size_t(f.label)], at = address_ + f.at;
            if (target == kUnbound) fail("a label that was never bound, used", at);
            const int64_t distance = int64_t(target) - (int64_t(at) + 4);
            switch (f.kind) {
                case Fix::branch8:
                    if (distance < -256 || distance > 254) fail("a conditional branch goes too far", at);
                    put_half(f.at, uint16_t(get_half(f.at) | (uint32_t(distance / 2) & 0xFF)));
                    break;
                case Fix::branch12:
                    if (distance < -4096 || distance > 4094) fail("a branch goes too far", at);
                    put_half(f.at, uint16_t(get_half(f.at) | (uint32_t(distance / 2) & 0xFFF)));
                    break;
                case Fix::pc4: {
                    const int64_t words = int64_t(target) - int64_t((at + 4) & ~3u);
                    if (words < 0 || words > 1020 || (words & 3)) fail("a literal is out of reach", at);
                    put_half(f.at, uint16_t(get_half(f.at) | uint32_t(words / 4)));
                    break;
                }
                case Fix::word: put_word(f.at, target); break;
                case Fix::half_distance: put_half(f.at, uint16_t(int64_t(target) - f.from)); break;
            }
        }
        fixes_.clear();
    }

    uint32_t address_;
    Profile profile_;
    bool big_;
    std::vector<uint8_t> bytes_;
    std::vector<uint32_t> labels_;
    std::vector<Fix> fixes_;
    std::vector<Wait> waiting_;
    std::vector<ProgramFunction> functions_;
};

// What a maker (nue_sh_guest) does at its end: writes <folder>/<name>.nshp and <folder>/<name>.toml with the lines of [main] given in `more` ("runtime_header = \"...\"\ncheckpoints = true\n") and whatever follows
// them (`rest`: [[section]], [[copy]], ...).
inline bool write_guest(const std::string& folder, const std::string& name, const Program& program, const std::string& more = "", const std::string& rest = "") {
    if (!program.save_file(folder + "/" + name + ".nshp")) return false;
    const std::string path = folder + "/" + name + ".toml";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const std::string text = "[main]\nprogram = \"" + name + ".nshp\"\noutput = \"generated\"\nname = \"" + name + "\"\n" + more + "\n" + rest;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

}  // namespace nue::legacy::sh::test
