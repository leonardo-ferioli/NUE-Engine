// An assembler for programs of the vector units: every instruction of both halves as a function that gives its word, and a program that puts words in pairs and finds the labels of its branches.
//
//   Program p;
//   const int again = p.label();
//   p.mark(again);
//   p(ADDi(xyzw, 2, 1), LQI(xyz, 3, 5));             add.xyzw vf2, vf1, I | lqi.xyz vf3, (vi5++)
//   p(IBNE(6, 5, again));                            the upper half does nothing
//   p(NOP);                                          its slot
//   p.end();                                         an E bit, and the pair after it
//
// Registers are plain numbers. The order of the operands is the assembler's: destination first.
//
// Ported from Play!, tools/VuTest/VuAssembler.{h,cpp} of https://github.com/jpd002/Play-, commit fcca0c4ad8dc6cbc4f182194a067247a9c564f7c: programs, labels, and the words of the 42 instructions it has. BSD-2-Clause,
// copyright (c) 2006-2026 Jean-Philip Desjardins: src/legacy/ps2/vu/licenses/jpd002__Play-.txt. The numbers of the other instructions are those of ps2autotests, tests/vu/assemble/ops.cpp of
// https://github.com/unknownbrackets/ps2autotests, commit 97469ffbed8631277b94e28d01dabd702aa97ef3, whose programs ran on a console. ISC, copyright (c) 2014 ps2autotests project contributors:
// src/legacy/ps2/vu/licenses/unknownbrackets__ps2autotests.txt.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace vu_test {

enum Dest : uint32_t { none, w, z, zw, y, yw, yz, yzw, x, xw, xz, xzw, xy, xyw, xyz, xyzw };
enum Field : uint32_t { lane_x, lane_y, lane_z, lane_w };

struct UpperWord { uint32_t word; };
struct LowerWord { uint32_t word; int label = -1; };

inline constexpr uint32_t I_BIT = 0x80000000, E_BIT = 0x40000000, M_BIT = 0x20000000, D_BIT = 0x10000000, T_BIT = 0x08000000;
constexpr UpperWord operator|(UpperWord a, uint32_t bits) { return {a.word | bits}; }

// ---------------------------------------------------------------------------------------------------- the upper half
constexpr UpperWord upper_word(uint32_t code, uint32_t dest, uint32_t fd, uint32_t fs, uint32_t ft) { return {code | fd << 6 | fs << 11 | ft << 16 | dest << 21}; }
inline constexpr UpperWord NOP = {0x000002FF};

// name(dest, fd, fs, ft), name##bc with one lane of ft, name##i with I
#define VU_TEST_THREE(name, lanes, with_i, vector) \
    constexpr UpperWord name(Dest dest, uint32_t fd, uint32_t fs, uint32_t ft) { return upper_word(vector, dest, fd, fs, ft); } \
    constexpr UpperWord name##bc(Dest dest, uint32_t fd, uint32_t fs, uint32_t ft, Field lane) { return upper_word(uint32_t(lanes) | lane, dest, fd, fs, ft); } \
    constexpr UpperWord name##i(Dest dest, uint32_t fd, uint32_t fs) { return upper_word(with_i, dest, fd, fs, 0); }
#define VU_TEST_WITH_Q(name, with_q) \
    constexpr UpperWord name##q(Dest dest, uint32_t fd, uint32_t fs) { return upper_word(with_q, dest, fd, fs, 0); }
// name##A(dest, fs, ft): to the accumulator
#define VU_TEST_ACC(name, lanes, with_i, with_q, vector) \
    constexpr UpperWord name(Dest dest, uint32_t fs, uint32_t ft) { return upper_word(vector, dest, 0, fs, ft); } \
    constexpr UpperWord name##bc(Dest dest, uint32_t fs, uint32_t ft, Field lane) { return upper_word(uint32_t(lanes) | lane, dest, 0, fs, ft); } \
    constexpr UpperWord name##i(Dest dest, uint32_t fs) { return upper_word(with_i, dest, 0, fs, 0); } \
    constexpr UpperWord name##q(Dest dest, uint32_t fs) { return upper_word(with_q, dest, 0, fs, 0); }
#define VU_TEST_UNARY(name, code) \
    constexpr UpperWord name(Dest dest, uint32_t ft, uint32_t fs) { return upper_word(code, dest, 0, fs, ft); }

VU_TEST_THREE(ADD, 0x00, 0x22, 0x28)
VU_TEST_THREE(SUB, 0x04, 0x26, 0x2C)
VU_TEST_THREE(MADD, 0x08, 0x23, 0x29)
VU_TEST_THREE(MSUB, 0x0C, 0x27, 0x2D)
VU_TEST_THREE(MAX, 0x10, 0x1D, 0x2B)
VU_TEST_THREE(MINI, 0x14, 0x1F, 0x2F)
VU_TEST_THREE(MUL, 0x18, 0x1E, 0x2A)
VU_TEST_WITH_Q(ADD, 0x20)
VU_TEST_WITH_Q(SUB, 0x24)
VU_TEST_WITH_Q(MADD, 0x21)
VU_TEST_WITH_Q(MSUB, 0x25)
VU_TEST_WITH_Q(MUL, 0x1C)
VU_TEST_ACC(ADDA, 0x03C, 0x23E, 0x23C, 0x2BC)
VU_TEST_ACC(SUBA, 0x07C, 0x27E, 0x27C, 0x2FC)
VU_TEST_ACC(MADDA, 0x0BC, 0x23F, 0x23D, 0x2BD)
VU_TEST_ACC(MSUBA, 0x0FC, 0x27F, 0x27D, 0x2FD)
VU_TEST_ACC(MULA, 0x1BC, 0x1FE, 0x1FC, 0x2BE)
VU_TEST_UNARY(ITOF0, 0x13C)
VU_TEST_UNARY(ITOF4, 0x13D)
VU_TEST_UNARY(ITOF12, 0x13E)
VU_TEST_UNARY(ITOF15, 0x13F)
VU_TEST_UNARY(FTOI0, 0x17C)
VU_TEST_UNARY(FTOI4, 0x17D)
VU_TEST_UNARY(FTOI12, 0x17E)
VU_TEST_UNARY(FTOI15, 0x17F)
VU_TEST_UNARY(ABS, 0x1FD)
#undef VU_TEST_THREE
#undef VU_TEST_WITH_Q
#undef VU_TEST_ACC
#undef VU_TEST_UNARY
constexpr UpperWord CLIP(uint32_t fs, uint32_t ft) { return upper_word(0x1FF, xyz, 0, fs, ft); }
constexpr UpperWord OPMULA(uint32_t fs, uint32_t ft) { return upper_word(0x2FE, xyz, 0, fs, ft); }
constexpr UpperWord OPMSUB(uint32_t fd, uint32_t fs, uint32_t ft) { return upper_word(0x02E, xyz, fd, fs, ft); }

// ---------------------------------------------------------------------------------------------------- the lower half
constexpr LowerWord lower_main(uint32_t code, uint32_t dest, uint32_t t, uint32_t s, uint32_t n) { return {code << 25 | dest << 21 | t << 16 | s << 11 | n}; }
constexpr LowerWord lower_second(uint32_t code, uint32_t dest, uint32_t t, uint32_t s, uint32_t d = 0) { return {0x80000000 | code | d << 6 | s << 11 | t << 16 | dest << 21}; }
constexpr uint32_t imm11(int n) { return uint32_t(n) & 0x7FF; }
constexpr uint32_t imm12(uint32_t n) { return (n & 0x7FF) | (n & 0x800) << 10; }
constexpr uint32_t imm15(uint32_t n) { return (n & 0x7FF) | (n & 0x7800) << 10; }

inline constexpr LowerWord LNOP = {0x8000033C};

constexpr LowerWord LQ(Dest dest, uint32_t ft, int n, uint32_t is) { return lower_main(0x00, dest, ft, is, imm11(n)); }
constexpr LowerWord SQ(Dest dest, uint32_t fs, int n, uint32_t it) { return lower_main(0x01, dest, it, fs, imm11(n)); }
constexpr LowerWord ILW(Dest dest, uint32_t it, int n, uint32_t is) { return lower_main(0x04, dest, it, is, imm11(n)); }
constexpr LowerWord ISW(Dest dest, uint32_t it, int n, uint32_t is) { return lower_main(0x05, dest, it, is, imm11(n)); }
constexpr LowerWord LQI(Dest dest, uint32_t ft, uint32_t is) { return lower_second(0x37C, dest, ft, is); }
constexpr LowerWord SQI(Dest dest, uint32_t fs, uint32_t it) { return lower_second(0x37D, dest, it, fs); }
constexpr LowerWord LQD(Dest dest, uint32_t ft, uint32_t is) { return lower_second(0x37E, dest, ft, is); }
constexpr LowerWord SQD(Dest dest, uint32_t fs, uint32_t it) { return lower_second(0x37F, dest, it, fs); }
constexpr LowerWord ILWR(Dest dest, uint32_t it, uint32_t is) { return lower_second(0x3FE, dest, it, is); }
constexpr LowerWord ISWR(Dest dest, uint32_t it, uint32_t is) { return lower_second(0x3FF, dest, it, is); }

constexpr LowerWord IADDIU(uint32_t it, uint32_t is, uint32_t n) { return lower_main(0x08, 0, it, is, imm15(n)); }
constexpr LowerWord ISUBIU(uint32_t it, uint32_t is, uint32_t n) { return lower_main(0x09, 0, it, is, imm15(n)); }
constexpr LowerWord IADDI(uint32_t it, uint32_t is, int n) { return lower_second(0x32, 0, it, is, uint32_t(n) & 31); }
constexpr LowerWord IADD(uint32_t id, uint32_t is, uint32_t it) { return lower_second(0x30, 0, it, is, id); }
constexpr LowerWord ISUB(uint32_t id, uint32_t is, uint32_t it) { return lower_second(0x31, 0, it, is, id); }
constexpr LowerWord IAND(uint32_t id, uint32_t is, uint32_t it) { return lower_second(0x34, 0, it, is, id); }
constexpr LowerWord IOR(uint32_t id, uint32_t is, uint32_t it) { return lower_second(0x35, 0, it, is, id); }

constexpr LowerWord FCEQ(uint32_t n) { return {0x10u << 25 | n}; }                      // to vi1, like the next three
constexpr LowerWord FCAND(uint32_t n) { return {0x12u << 25 | n}; }
constexpr LowerWord FCOR(uint32_t n) { return {0x13u << 25 | n}; }
constexpr LowerWord FCSET(uint32_t n) { return {0x11u << 25 | n}; }
constexpr LowerWord FCGET(uint32_t it) { return lower_main(0x1C, 0, it, 0, 0); }
constexpr LowerWord FSEQ(uint32_t it, uint32_t n) { return lower_main(0x14, 0, it, 0, imm12(n)); }
constexpr LowerWord FSSET(uint32_t n) { return lower_main(0x15, 0, 0, 0, imm12(n)); }
constexpr LowerWord FSAND(uint32_t it, uint32_t n) { return lower_main(0x16, 0, it, 0, imm12(n)); }
constexpr LowerWord FSOR(uint32_t it, uint32_t n) { return lower_main(0x17, 0, it, 0, imm12(n)); }
constexpr LowerWord FMEQ(uint32_t it, uint32_t is) { return lower_main(0x18, 0, it, is, 0); }
constexpr LowerWord FMAND(uint32_t it, uint32_t is) { return lower_main(0x1A, 0, it, is, 0); }
constexpr LowerWord FMOR(uint32_t it, uint32_t is) { return lower_main(0x1B, 0, it, is, 0); }

// Branches go to a label
constexpr LowerWord to_label(LowerWord l, int label) { return {l.word, label}; }
constexpr LowerWord B(int label) { return to_label(lower_main(0x20, 0, 0, 0, 0), label); }
constexpr LowerWord BAL(uint32_t it, int label) { return to_label(lower_main(0x21, 0, it, 0, 0), label); }
constexpr LowerWord JR(uint32_t is) { return lower_main(0x24, 0, 0, is, 0); }
constexpr LowerWord JALR(uint32_t it, uint32_t is) { return lower_main(0x25, 0, it, is, 0); }
constexpr LowerWord IBEQ(uint32_t it, uint32_t is, int label) { return to_label(lower_main(0x28, 0, it, is, 0), label); }
constexpr LowerWord IBNE(uint32_t it, uint32_t is, int label) { return to_label(lower_main(0x29, 0, it, is, 0), label); }
constexpr LowerWord IBLTZ(uint32_t is, int label) { return to_label(lower_main(0x2C, 0, 0, is, 0), label); }
constexpr LowerWord IBGTZ(uint32_t is, int label) { return to_label(lower_main(0x2D, 0, 0, is, 0), label); }
constexpr LowerWord IBLEZ(uint32_t is, int label) { return to_label(lower_main(0x2E, 0, 0, is, 0), label); }
constexpr LowerWord IBGEZ(uint32_t is, int label) { return to_label(lower_main(0x2F, 0, 0, is, 0), label); }

constexpr LowerWord MOVE(Dest dest, uint32_t ft, uint32_t fs) { return lower_second(0x33C, dest, ft, fs); }
constexpr LowerWord MR32(Dest dest, uint32_t ft, uint32_t fs) { return lower_second(0x33D, dest, ft, fs); }
constexpr LowerWord MTIR(uint32_t it, uint32_t fs, Field fsf) { return lower_second(0x3FC, fsf, it, fs); }
constexpr LowerWord MFIR(Dest dest, uint32_t ft, uint32_t is) { return lower_second(0x3FD, dest, ft, is); }
constexpr LowerWord RNEXT(Dest dest, uint32_t ft) { return lower_second(0x43C, dest, ft, 0); }
constexpr LowerWord RGET(Dest dest, uint32_t ft) { return lower_second(0x43D, dest, ft, 0); }
constexpr LowerWord RINIT(uint32_t fs, Field fsf) { return lower_second(0x43E, fsf, 0, fs); }
constexpr LowerWord RXOR(uint32_t fs, Field fsf) { return lower_second(0x43F, fsf, 0, fs); }

constexpr LowerWord DIV(uint32_t fs, Field fsf, uint32_t ft, Field ftf) { return lower_second(0x3BC, uint32_t(ftf) << 2 | fsf, ft, fs); }
constexpr LowerWord SQRT(uint32_t ft, Field ftf) { return lower_second(0x3BD, uint32_t(ftf) << 2, ft, 0); }
constexpr LowerWord RSQRT(uint32_t fs, Field fsf, uint32_t ft, Field ftf) { return lower_second(0x3BE, uint32_t(ftf) << 2 | fsf, ft, fs); }
inline constexpr LowerWord WAITQ = {0x800003BF}, WAITP = {0x800007BF};
constexpr LowerWord MFP(Dest dest, uint32_t ft) { return lower_second(0x67C, dest, ft, 0); }
constexpr LowerWord XTOP(uint32_t it) { return lower_second(0x6BC, 0, it, 0); }
constexpr LowerWord XITOP(uint32_t it) { return lower_second(0x6BD, 0, it, 0); }
constexpr LowerWord XGKICK(uint32_t is) { return lower_second(0x6FC, 0, 0, is); }
constexpr LowerWord ESADD(uint32_t fs) { return lower_second(0x73C, xyz, 0, fs); }
constexpr LowerWord ERSADD(uint32_t fs) { return lower_second(0x73D, xyz, 0, fs); }
constexpr LowerWord ELENG(uint32_t fs) { return lower_second(0x73E, xyz, 0, fs); }
constexpr LowerWord ERLENG(uint32_t fs) { return lower_second(0x73F, xyz, 0, fs); }
constexpr LowerWord EATANxy(uint32_t fs) { return lower_second(0x77C, xy, 0, fs); }
constexpr LowerWord EATANxz(uint32_t fs) { return lower_second(0x77D, xz, 0, fs); }
constexpr LowerWord ESUM(uint32_t fs) { return lower_second(0x77E, xyzw, 0, fs); }
constexpr LowerWord ESQRT(uint32_t fs, Field fsf) { return lower_second(0x7BC, fsf, 0, fs); }
constexpr LowerWord ERSQRT(uint32_t fs, Field fsf) { return lower_second(0x7BD, fsf, 0, fs); }
constexpr LowerWord ERCPR(uint32_t fs, Field fsf) { return lower_second(0x7BE, fsf, 0, fs); }
constexpr LowerWord ESIN(uint32_t fs, Field fsf) { return lower_second(0x7FC, fsf, 0, fs); }
constexpr LowerWord EATAN(uint32_t fs, Field fsf) { return lower_second(0x7FD, fsf, 0, fs); }
constexpr LowerWord EEXP(uint32_t fs, Field fsf) { return lower_second(0x7FE, fsf, 0, fs); }

// ---------------------------------------------------------------------------------------------------- programs
inline uint32_t bits_of(float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    return bits;
}

class Program {
public:
    void operator()(UpperWord u, LowerWord l) {
        if (l.label >= 0) branches_.push_back({pairs(), l.label});
        words_.push_back(l.word);
        words_.push_back(u.word);
    }
    void operator()(UpperWord u) { (*this)(u, LNOP); }
    void operator()(LowerWord l) { (*this)(NOP, l); }
    // The I bit: the upper half runs with the old I, then I is `v`
    void loi(uint32_t v, UpperWord u = NOP) { (*this)(u | I_BIT, LowerWord{v}); }
    void loi(float v, UpperWord u = NOP) { loi(bits_of(v), u); }
    void nops(unsigned n) { while (n--) (*this)(NOP); }
    void end() {
        (*this)(NOP | E_BIT);
        (*this)(NOP);
    }

    int label() {
        places_.push_back(kNowhere);
        return int(places_.size()) - 1;
    }
    void mark(int label) { places_[size_t(label)] = pairs(); }
    int here() {
        const int l = label();
        mark(l);
        return l;
    }
    uint32_t pairs() const { return uint32_t(words_.size() / 2); }
    uint32_t bytes() const { return uint32_t(words_.size() * 4); }

    // The words, lower half first, with the branches filled in. A program is written for any address: branches are relative.
    const std::vector<uint32_t>& words() {
        for (const Branch& b : branches_) {
            const uint32_t place = places_[size_t(b.label)];
            const int64_t distance = int64_t(place) - int64_t(b.from) - 1;
            if (place == kNowhere || distance < -1024 || distance > 1023) {
                std::printf("a branch at pair %u goes to a label that is nowhere, or too far away\n", b.from);
                std::exit(1);
            }
            uint32_t& word = words_[size_t(b.from) * 2];
            word = (word & ~0x7FFu) | (uint32_t(distance) & 0x7FF);
        }
        branches_.clear();
        return words_;
    }

private:
    static constexpr uint32_t kNowhere = ~0u;
    struct Branch { uint32_t from; int label; };
    std::vector<uint32_t> words_, places_;
    std::vector<Branch> branches_;
};

}  // namespace vu_test
