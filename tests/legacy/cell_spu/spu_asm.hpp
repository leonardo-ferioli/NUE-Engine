// Programs for an SPU that the tests write themselves, from the table that the interpreter and the recompiler use: no toolchain, no file of a console.
//
//   Assembler a(0x100);
//   const Label loop = a.label();
//   a.i(Op::il, 3, 10);
//   a.bind(loop);
//   a.i(Op::ai, 3, 3, -1);             operands in the assembler's order: rt, ra, a number. A load is (Op::lqd, rt, 16, ra), as in "lqd $rt, 16($ra)"
//   a.to(Op::brnz, 3, loop);           a branch, a load or a store by a label; the last argument
//   a.stop(0x102);
//   a.place(ls);                       into a local store; a.elf(0x100, "name"): as a program file
//
// What cannot be encoded, or a label that is nowhere, ends the test program with a text.
#pragma once
#include "decode/spu_isa.hpp"
#include "nue_legacy/cell_spu/context.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace nue::legacy::cell_spu::test {

using isa::Op;
struct Label { size_t number; };

class Assembler {
public:
    explicit Assembler(uint32_t address = 0) : base_(address) { if (address % 4) fail("the code does not begin at a word", ""); }

    uint32_t base() const { return base_; }
    uint32_t here() const { return base_ + uint32_t(words_.size()) * 4; }

    // ---- instructions
    template <class... N> void i(Op op, N... operands) { put(op, {int32_t(operands)...}, 0); }
    template <class... N> void enabling(Op op, N... operands) { put(op, {int32_t(operands)...}, isa::kEnable); }                 // bie, biselde ...
    template <class... N> void disabling(Op op, N... operands) { put(op, {int32_t(operands)...}, isa::kDisable); }
    void word(uint32_t w) { words_.push_back(w); }

    // ---- labels
    Label label() { places_.push_back(kNowhere); return {places_.size() - 1}; }
    void bind(Label l) {
        if (places_[l.number] != kNowhere) fail("a label is bound twice", "");
        places_[l.number] = here();
    }
    Label bound() { const Label l = label(); bind(l); return l; }
    uint32_t address(Label l) const {
        if (places_[l.number] == kNowhere) fail("a label is not bound", "");
        return places_[l.number];
    }
    void to(Op op, Label l) { wait({words_.size(), op, 0, false, l}); }                                  // br, bra
    void to(Op op, int32_t rt, Label l) { wait({words_.size(), op, rt, true, l}); }                      // brnz, brsl, lqr, lqa, ila ...
    void word_of(Label l) { wait({words_.size(), Op::illegal, 0, false, l}); }                           // its address as data: a table of jumps

    // ---- what programs do all the time
    void load(int32_t rt, uint32_t value) {
        if (int32_t(value) == int32_t(int16_t(value))) return i(Op::il, rt, int32_t(value));
        i(Op::ilhu, rt, int32_t(value >> 16));
        if (value & 0xFFFF) i(Op::iohl, rt, int32_t(value & 0xFFFF));
    }
    void move(int32_t rt, int32_t ra) { i(Op::ori, rt, ra, 0); }
    void call(Label l) { to(Op::brsl, 0, l); }
    void back() { i(Op::bi, 0); }
    void stop(int32_t code) { i(Op::stop, code); }

    // ---- data
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { for (const uint32_t w : {a, b, c, d}) word(w); }
    void align(uint32_t bytes) { while (here() % bytes) i(here() % 8 ? Op::lnop : Op::nop); }
    void skip_to(uint32_t address) {
        if (address < here() || address % 4) fail("the code is past this address already", "");
        words_.resize((address - base_) / 4, 0);
    }

    // ---- the result
    std::vector<uint32_t> words() const {
        std::vector<uint32_t> all = words_;
        for (const Waiting& w : waiting_) {
            const uint32_t to = address(w.label), at = base_ + uint32_t(w.at) * 4;
            if (w.op == Op::illegal) { all[w.at] = to; continue; }
            const int32_t number = from_here(w.op) ? int32_t(to - at) : int32_t(to);
            all[w.at] = w.with_register ? encoded(w.op, {w.rt, number}, 0) : encoded(w.op, {number}, 0);
        }
        return all;
    }
    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> all;
        for (const uint32_t w : words()) put32(all, w);
        return all;
    }
    // Goes round at the end of the local store, as the program counter does.
    void place(uint8_t* ls) const {
        const std::vector<uint8_t> all = bytes();
        for (size_t n = 0; n < all.size(); ++n) ls[(base_ + n) & kAddressMask] = all[n];
    }
    // ELF32, big-endian, machine 23: one segment with the code, `zeros` bytes behind it that the file does not hold, and a note with the name.
    std::vector<uint8_t> elf(uint32_t entry, const char* name = "guest", uint32_t zeros = 0) const {
        constexpr uint32_t kHeader = 52, kSegment = 32, kNote = 0x34, kCode = 0x100;
        const std::vector<uint8_t> code = bytes();
        const uint32_t size = uint32_t(code.size());
        std::vector<uint8_t> f = {0x7F, 'E', 'L', 'F', 1, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        put16(f, 2), put16(f, 23), put32(f, 1), put32(f, entry), put32(f, kHeader), put32(f, 0), put32(f, 0);
        put16(f, kHeader), put16(f, kSegment), put16(f, 2), put16(f, 40), put16(f, 0), put16(f, 0);
        for (const uint32_t w : {1u, kCode, base_, base_, size, size + zeros, 7u, 0x80u}) put32(f, w);
        for (const uint32_t w : {4u, kHeader + 2 * kSegment, 0u, 0u, kNote, 0u, 0u, 0x10u}) put32(f, w);
        for (const uint32_t w : {8u, 32u, 1u}) put32(f, w);             // the note: the sizes of its name and of what it says, its type
        for (const char* c = "SPUNAME"; ; ++c) { f.push_back(uint8_t(*c)); if (!*c) break; }
        for (uint32_t n = 0; n < 32; ++n) f.push_back(n < 31 && n < std::strlen(name) ? uint8_t(name[n]) : 0);
        f.resize(kCode);
        f.insert(f.end(), code.begin(), code.end());
        return f;
    }

private:
    static constexpr uint32_t kNowhere = ~0u;
    struct Waiting { size_t at; Op op; int32_t rt; bool with_register; Label label; };

    static bool from_here(Op op) {
        switch (isa::info(op).shape) {
            case isa::Shape::LR: case isa::Shape::SR: case isa::Shape::BR: case isa::Shape::BRL: case isa::Shape::BRC: return true;
            default: return false;
        }
    }
    void wait(Waiting w) { waiting_.push_back(w); words_.push_back(0); }
    void put(Op op, std::initializer_list<int32_t> operands, uint8_t bits) { words_.push_back(encoded(op, operands, bits)); }
    static uint32_t encoded(Op op, std::initializer_list<int32_t> operands, uint8_t bits) {
        const std::optional<uint32_t> w = isa::encode(op, operands, bits);
        if (w) return *w;
        std::string all;
        for (const int32_t n : operands) all += " " + std::to_string(n);
        fail("these operands do not fit:", (std::string(isa::info(op).name) + all).c_str());
    }
    [[noreturn]] static void fail(const char* what, const char* where) {
        std::printf("spu_asm: %s %s\n", what, where);
        std::exit(2);
    }
    static void put16(std::vector<uint8_t>& f, uint32_t v) { f.push_back(uint8_t(v >> 8)), f.push_back(uint8_t(v)); }
    static void put32(std::vector<uint8_t>& f, uint32_t v) { put16(f, v >> 16), put16(f, v & 0xFFFF); }

    uint32_t base_;
    std::vector<uint32_t> words_, places_;
    std::vector<Waiting> waiting_;
};

}  // namespace nue::legacy::cell_spu::test
