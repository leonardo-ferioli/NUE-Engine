// A MIPS assembler for tests: guests are written in C++, so the repository holds no binary and nothing needs a MIPS toolchain. Every function appends one instruction (li and la two); labels may be used
// before they are bound. Branches and jumps do NOT get a delay slot by themselves: write the instruction that goes there, or nop().
//
//   Assembler a(0x80010000);
//   a.function("sum");                                       a symbol, until the next one
//   auto loop = a.label();
//   a.addu(v0, zero, zero);
//   a.bind(loop);
//   a.lw(t0, 0, a0);  a.addiu(a1, a1, -1);  a.addiu(a0, a0, 4);
//   a.bne(a1, zero, loop);  a.addu(v0, v0, t0);              the addu is the delay slot
//   a.jr(ra);  a.nop();
//   Program p = a.program(Profile::r3000a, "sum");
//
// Instructions of a single processor (MMI, VFPU, the geometry engine, vector units) are in headers of their own beside this one: they take an Assembler and append words.
#pragma once

#include "nue_legacy/mips/program.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nue::legacy::mips::test {

enum Reg : uint8_t { zero, at, v0, v1, a0, a1, a2, a3, t0, t1, t2, t3, t4, t5, t6, t7, s0, s1, s2, s3, s4, s5, s6, s7, t8, t9, k0, k1, gp, sp, fp, ra };

class Assembler {
public:
    struct Label { int id = -1; };

    explicit Assembler(uint32_t address, bool big_endian = false) : address_(address), big_(big_endian) {}

    uint32_t begin() const { return address_; }
    uint32_t here() const { return address_ + uint32_t(bytes_.size()); }          // of the next instruction
    Label label() { labels_.push_back(kUnbound); return Label{int(labels_.size()) - 1}; }
    void bind(Label l) { labels_[size_t(l.id)] = here(); }
    Label bound() { const Label l = label(); bind(l); return l; }                  // a label for the next instruction
    uint32_t address_of(Label l) const { return labels_[size_t(l.id)]; }           // once it is bound
    // The next instruction begins a function of this name (a symbol of the program). Its size is known when the next one begins, or at end_function().
    uint32_t function(const std::string& name) { end_function(); open_ = int(symbols_.size()); symbols_.push_back({name, 0, uint32_t(bytes_.size()), 0, SymbolKind::function}); return here(); }
    void end_function() { if (open_ >= 0) symbols_[size_t(open_)].size = uint32_t(bytes_.size()) - symbols_[size_t(open_)].offset; open_ = -1; }

    // ---- words
    void word(uint32_t w) { for (int i = 0; i < 4; ++i) bytes_.push_back(uint8_t(big_ ? w >> (24 - 8 * i) : w >> (8 * i))); }
    void half(uint16_t h) { bytes_.push_back(uint8_t(big_ ? h >> 8 : h)); bytes_.push_back(uint8_t(big_ ? h : h >> 8)); }
    void byte(uint8_t b) { bytes_.push_back(b); }
    void text(const char* s) { while (*s) byte(uint8_t(*s++)); byte(0); }
    void align(uint32_t n) { while (bytes_.size() % n) byte(0); }
    void pointer(Label l) { fix(l, RelocationType::abs32); word(0); }              // the address of a label, as data: an entry of a jump table
    void op_r(unsigned op, Reg rs, Reg rt, Reg rd, unsigned sa, unsigned fn) { word(op << 26 | unsigned(rs) << 21 | unsigned(rt) << 16 | unsigned(rd) << 11 | (sa & 31) << 6 | fn); }
    void op_i(unsigned op, Reg rs, Reg rt, int32_t imm) { word(op << 26 | unsigned(rs) << 21 | unsigned(rt) << 16 | (uint32_t(imm) & 0xFFFF)); }

    // ---- MIPS I
    void nop() { word(0); }
    void addu(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x21); }
    void add(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x20); }
    void subu(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x23); }
    void and_(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x24); }
    void or_(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x25); }
    void xor_(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x26); }
    void nor(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x27); }
    void slt(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x2A); }
    void sltu(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x2B); }
    void move(Reg rd, Reg rs) { or_(rd, rs, zero); }
    void sll(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, 0x00); }
    void srl(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, 0x02); }
    void sra(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, 0x03); }
    void sllv(Reg rd, Reg rt, Reg rs) { op_r(0, rs, rt, rd, 0, 0x04); }
    void srlv(Reg rd, Reg rt, Reg rs) { op_r(0, rs, rt, rd, 0, 0x06); }
    void srav(Reg rd, Reg rt, Reg rs) { op_r(0, rs, rt, rd, 0, 0x07); }
    void mult(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x18); }
    void multu(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x19); }
    void div(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x1A); }
    void divu(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x1B); }
    void mfhi(Reg rd) { op_r(0, zero, zero, rd, 0, 0x10); }
    void mthi(Reg rs) { op_r(0, rs, zero, zero, 0, 0x11); }
    void mflo(Reg rd) { op_r(0, zero, zero, rd, 0, 0x12); }
    void mtlo(Reg rs) { op_r(0, rs, zero, zero, 0, 0x13); }
    void addi(Reg rt, Reg rs, int32_t imm) { op_i(0x08, rs, rt, imm); }
    void addiu(Reg rt, Reg rs, int32_t imm) { op_i(0x09, rs, rt, imm); }
    void slti(Reg rt, Reg rs, int32_t imm) { op_i(0x0A, rs, rt, imm); }
    void sltiu(Reg rt, Reg rs, int32_t imm) { op_i(0x0B, rs, rt, imm); }
    void andi(Reg rt, Reg rs, uint32_t imm) { op_i(0x0C, rs, rt, int32_t(imm)); }
    void ori(Reg rt, Reg rs, uint32_t imm) { op_i(0x0D, rs, rt, int32_t(imm)); }
    void xori(Reg rt, Reg rs, uint32_t imm) { op_i(0x0E, rs, rt, int32_t(imm)); }
    void lui(Reg rt, uint32_t imm) { op_i(0x0F, zero, rt, int32_t(imm)); }
    void li(Reg rt, uint32_t value) { lui(rt, value >> 16); ori(rt, rt, value & 0xFFFF); }                    // always two instructions
    void la(Reg rt, Label l) { fix(l, RelocationType::high16); lui(rt, 0); fix(l, RelocationType::low16); addiu(rt, rt, 0); }
    // Loads and stores as the assembler writes them: lw rt, offset(base).
    void lb(Reg rt, int32_t o, Reg b) { op_i(0x20, b, rt, o); }
    void lh(Reg rt, int32_t o, Reg b) { op_i(0x21, b, rt, o); }
    void lwl(Reg rt, int32_t o, Reg b) { op_i(0x22, b, rt, o); }
    void lw(Reg rt, int32_t o, Reg b) { op_i(0x23, b, rt, o); }
    void lbu(Reg rt, int32_t o, Reg b) { op_i(0x24, b, rt, o); }
    void lhu(Reg rt, int32_t o, Reg b) { op_i(0x25, b, rt, o); }
    void lwr(Reg rt, int32_t o, Reg b) { op_i(0x26, b, rt, o); }
    void sb(Reg rt, int32_t o, Reg b) { op_i(0x28, b, rt, o); }
    void sh(Reg rt, int32_t o, Reg b) { op_i(0x29, b, rt, o); }
    void swl(Reg rt, int32_t o, Reg b) { op_i(0x2A, b, rt, o); }
    void sw(Reg rt, int32_t o, Reg b) { op_i(0x2B, b, rt, o); }
    void swr(Reg rt, int32_t o, Reg b) { op_i(0x2E, b, rt, o); }
    void lw_low(Reg rt, Label l, Reg b) { fix(l, RelocationType::low16); op_i(0x23, b, rt, 0); }               // lw rt, %lo(l)(b), with lui_high before it
    void lui_high(Reg rt, Label l) { fix(l, RelocationType::high16); lui(rt, 0); }

    void beq(Reg rs, Reg rt, Label l) { branch(0x04, rs, rt, l); }
    void bne(Reg rs, Reg rt, Label l) { branch(0x05, rs, rt, l); }
    void blez(Reg rs, Label l) { branch(0x06, rs, zero, l); }
    void bgtz(Reg rs, Label l) { branch(0x07, rs, zero, l); }
    void bltz(Reg rs, Label l) { branch(0x01, rs, Reg(0x00), l); }
    void bgez(Reg rs, Label l) { branch(0x01, rs, Reg(0x01), l); }
    void bltzal(Reg rs, Label l) { branch(0x01, rs, Reg(0x10), l); }
    void bgezal(Reg rs, Label l) { branch(0x01, rs, Reg(0x11), l); }
    void b(Label l) { beq(zero, zero, l); }
    void j(Label l) { fix(l, RelocationType::jump26); word(0x02u << 26); }
    void jal(Label l) { fix(l, RelocationType::jump26); word(0x03u << 26); }
    void j(uint32_t target) { word(0x02u << 26 | (target >> 2 & 0x03FFFFFF)); }
    void jal(uint32_t target) { word(0x03u << 26 | (target >> 2 & 0x03FFFFFF)); }
    void jr(Reg rs) { op_r(0, rs, zero, zero, 0, 0x08); }
    void jalr(Reg rs, Reg rd = ra) { op_r(0, rs, zero, rd, 0, 0x09); }
    void syscall(uint32_t code = 0) { word((code & 0xFFFFF) << 6 | 0x0C); }
    void break_(uint32_t code = 0) { word((code & 0xFFFFF) << 6 | 0x0D); }
    void mfc0(Reg rt, unsigned reg) { word(0x10u << 26 | unsigned(rt) << 16 | reg << 11); }
    void mtc0(Reg rt, unsigned reg) { word(0x10u << 26 | 0x04u << 21 | unsigned(rt) << 16 | reg << 11); }

    // ---- MIPS II and III
    void beql(Reg rs, Reg rt, Label l) { branch(0x14, rs, rt, l); }
    void bnel(Reg rs, Reg rt, Label l) { branch(0x15, rs, rt, l); }
    void blezl(Reg rs, Label l) { branch(0x16, rs, zero, l); }
    void bgtzl(Reg rs, Label l) { branch(0x17, rs, zero, l); }
    void bltzl(Reg rs, Label l) { branch(0x01, rs, Reg(0x02), l); }
    void bgezl(Reg rs, Label l) { branch(0x01, rs, Reg(0x03), l); }
    void daddu(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x2D); }
    void dsubu(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x2F); }
    void daddiu(Reg rt, Reg rs, int32_t imm) { op_i(0x19, rs, rt, imm); }
    void dsll(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, sa < 32 ? 0x38 : 0x3C); }               // 0 to 63: the 32 form when it is needed
    void dsrl(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, sa < 32 ? 0x3A : 0x3E); }
    void dsra(Reg rd, Reg rt, unsigned sa) { op_r(0, zero, rt, rd, sa, sa < 32 ? 0x3B : 0x3F); }
    void dmult(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x1C); }
    void ddiv(Reg rs, Reg rt) { op_r(0, rs, rt, zero, 0, 0x1E); }
    void ld(Reg rt, int32_t o, Reg b) { op_i(0x37, b, rt, o); }
    void sd(Reg rt, int32_t o, Reg b) { op_i(0x3F, b, rt, o); }
    void lwu(Reg rt, int32_t o, Reg b) { op_i(0x27, b, rt, o); }
    void ldl(Reg rt, int32_t o, Reg b) { op_i(0x1A, b, rt, o); }
    void ldr(Reg rt, int32_t o, Reg b) { op_i(0x1B, b, rt, o); }
    void sdl(Reg rt, int32_t o, Reg b) { op_i(0x2C, b, rt, o); }
    void sdr(Reg rt, int32_t o, Reg b) { op_i(0x2D, b, rt, o); }
    void movz(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x0A); }
    void movn(Reg rd, Reg rs, Reg rt) { op_r(0, rs, rt, rd, 0, 0x0B); }

    // ---- coprocessor 1. fmt: 16 single, 17 double, 20 word, 21 long
    void cop1(unsigned fmt, unsigned ft, unsigned fs, unsigned fd, unsigned fn) { word(0x11u << 26 | fmt << 21 | ft << 16 | fs << 11 | fd << 6 | fn); }
    void mfc1(Reg rt, unsigned fs) { word(0x11u << 26 | unsigned(rt) << 16 | fs << 11); }
    void mtc1(Reg rt, unsigned fs) { word(0x11u << 26 | 0x04u << 21 | unsigned(rt) << 16 | fs << 11); }
    void cfc1(Reg rt, unsigned fs) { word(0x11u << 26 | 0x02u << 21 | unsigned(rt) << 16 | fs << 11); }
    void ctc1(Reg rt, unsigned fs) { word(0x11u << 26 | 0x06u << 21 | unsigned(rt) << 16 | fs << 11); }
    void lwc1(unsigned ft, int32_t o, Reg b) { op_i(0x31, b, Reg(ft), o); }
    void swc1(unsigned ft, int32_t o, Reg b) { op_i(0x39, b, Reg(ft), o); }
    void bc1f(Label l) { branch(0x11, Reg(0x08), Reg(0x00), l); }
    void bc1t(Label l) { branch(0x11, Reg(0x08), Reg(0x01), l); }
    void branch(unsigned op, Reg rs, Reg rt, Label l) { fixes_.push_back({uint32_t(bytes_.size()), l.id, RelocationType::none}); op_i(op, rs, rt, 0); }

    // ---- the result. A mistake (a label that was never bound, a branch too far) ends the program with a message: this is a test's own code.
    std::vector<uint8_t> finish() {
        end_function();
        for (const Fix& f : fixes_) {
            const uint32_t target = labels_[size_t(f.label)];
            if (target == kUnbound) die("a label was used and never bound");
            uint32_t w = read(f.offset);
            switch (f.type) {
            case RelocationType::none: {
                const int64_t distance = (int64_t(target) - int64_t(address_ + f.offset + 4)) / 4;
                if (distance < -32768 || distance > 32767) die("a branch goes too far");
                w |= uint32_t(distance) & 0xFFFF;
                break;
            }
            case RelocationType::jump26: w |= target >> 2 & 0x03FFFFFF; break;
            case RelocationType::high16: w |= (target + 0x8000) >> 16; break;
            case RelocationType::low16: w |= target & 0xFFFF; break;
            default: w = target; break;
            }
            write(f.offset, w);
            if (f.type != RelocationType::none) relocations_.push_back({0, f.offset, f.type, 0, target - address_});
        }
        fixes_.clear();
        return bytes_;
    }
    // One section at the assembler's address, with its symbols and relocations. `memory` bytes in all when it is more than what was written (zeros after it).
    Program program(Profile profile, const std::string& name, uint32_t entry = 0, uint32_t memory = 0) {
        Program p;
        p.profile = profile;
        p.name = name;
        p.entry = entry ? entry : address_;
        ProgramSection s;
        s.name = ".text";
        s.address = address_;
        s.bytes = finish();
        s.size = memory > s.bytes.size() ? memory : uint32_t(s.bytes.size());
        s.code = s.writable = true;
        p.sections.push_back(std::move(s));
        p.symbols = symbols_;
        p.relocations = relocations_;
        return p;
    }
    const std::vector<ProgramSymbol>& symbols() const { return symbols_; }

private:
    static constexpr uint32_t kUnbound = 0xFFFFFFFF;
    struct Fix { uint32_t offset; int label; RelocationType type; };
    void fix(Label l, RelocationType type) { fixes_.push_back({uint32_t(bytes_.size()), l.id, type}); }
    [[noreturn]] static void die(const char* text) { std::fprintf(stderr, "assembler: %s\n", text); std::exit(1); }
    uint32_t read(uint32_t at) const { uint32_t w = 0; for (int i = 0; i < 4; ++i) w |= uint32_t(bytes_[at + size_t(i)]) << (big_ ? 24 - 8 * i : 8 * i); return w; }
    void write(uint32_t at, uint32_t w) { for (int i = 0; i < 4; ++i) bytes_[at + size_t(i)] = uint8_t(w >> (big_ ? 24 - 8 * i : 8 * i)); }

    uint32_t address_;
    bool big_;
    std::vector<uint8_t> bytes_;
    std::vector<uint32_t> labels_;
    std::vector<Fix> fixes_;
    std::vector<ProgramSymbol> symbols_;
    std::vector<ProgramRelocation> relocations_;
    int open_ = -1;
};

// What a MAKER of nue_mips_guest writes (src/legacy/mips/cmake/NueMipsGuest.cmake): <folder>/<name>.nmp and <folder>/<name>.toml. `settings` are more lines of [main], and whatever tables follow.
inline int write_guest(const std::string& folder, const std::string& name, const Program& program, const std::string& settings = "") {
    if (!program.save_file(folder + "/" + name + ".nmp")) { std::fprintf(stderr, "cannot write %s/%s.nmp\n", folder.c_str(), name.c_str()); return 1; }
    std::FILE* f = std::fopen((folder + "/" + name + ".toml").c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s/%s.toml\n", folder.c_str(), name.c_str()); return 1; }
    std::fprintf(f, "[main]\nprogram = \"%s.nmp\"\noutput = \"generated\"\nname = \"%s\"\n%s\n", name.c_str(), name.c_str(), settings.c_str());
    std::fclose(f);
    return 0;
}

}  // namespace nue::legacy::mips::test
