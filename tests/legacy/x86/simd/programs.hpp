// The programs of the guest: what titles and their libraries do with the two sets. Included by make_guest.cpp only.
#pragma once
#include "legacy/x86/asm.hpp"
#include "layout.hpp"

#include <functional>

namespace x86_test {

inline Operand mm(int n) { return reg(ZydisRegister(ZYDIS_REGISTER_MM0 + n)); }
inline Operand xmm(int n) { return reg(ZydisRegister(ZYDIS_REGISTER_XMM0 + n)); }

struct Programs {
    Asm& a;
    const std::function<void(const std::string&)> begin;

    void op(ZydisMnemonic m, std::initializer_list<Operand> operands = {}) { a.op(m, operands); }
    Operand arg(int n, uint16_t bytes = 4) { return mem(esp, 4 + 4 * n, bytes); }
    void take(std::initializer_list<Operand> registers) { int n = 0; for (const Operand& r : registers) op(ZYDIS_MNEMONIC_MOV, {r, arg(n++)}); }      // the first arguments
    void splat(int x, int lane) { op(ZYDIS_MNEMONIC_SHUFPS, {xmm(x), xmm(x), imm(uint32_t(lane * 0x55))}); }

    // void transpose_halves(float* out, const float* in): 4 x 4, rows read and written in halves
    void transpose_halves() {
        begin("transpose_halves");
        take({edx, ecx});
        const struct { int x, offset; } low[] = {{1, 0x00}, {3, 0x08}, {5, 0x20}, {4, 0x28}};
        for (const auto& l : low) {
            op(ZYDIS_MNEMONIC_MOVLPS, {xmm(l.x), mem(ecx, l.offset, 8)});
            op(ZYDIS_MNEMONIC_MOVHPS, {xmm(l.x), mem(ecx, l.offset + 0x10, 8)});
        }
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(0), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(2), xmm(3)});
        op(ZYDIS_MNEMONIC_SHUFPS, {xmm(0), xmm(5), imm(0x88)});
        op(ZYDIS_MNEMONIC_SHUFPS, {xmm(1), xmm(5), imm(0xDD)});
        op(ZYDIS_MNEMONIC_SHUFPS, {xmm(2), xmm(4), imm(0x88)});
        op(ZYDIS_MNEMONIC_SHUFPS, {xmm(3), xmm(4), imm(0xDD)});
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, 0, 16), xmm(0)});
        op(ZYDIS_MNEMONIC_MOVLPS, {mem(edx, 0x10, 8), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVHPS, {mem(edx, 0x18, 8), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVNTPS, {mem(edx, 0x20, 16), xmm(2)});
        op(ZYDIS_MNEMONIC_MOVAPS, {mem(edx, 0x30, 16), xmm(3)});
        a.ret();
    }
    // The same with unpack instructions and the registers' halves.
    void transpose_unpacked() {
        begin("transpose_unpacked");
        take({edx, ecx});
        for (int n = 0; n < 4; ++n) op(ZYDIS_MNEMONIC_MOVUPS, {xmm(n), mem(ecx, 16 * n, 16)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(4), xmm(0)});
        op(ZYDIS_MNEMONIC_UNPCKLPS, {xmm(0), xmm(1)});
        op(ZYDIS_MNEMONIC_UNPCKHPS, {xmm(4), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(5), xmm(2)});
        op(ZYDIS_MNEMONIC_UNPCKLPS, {xmm(2), xmm(3)});
        op(ZYDIS_MNEMONIC_UNPCKHPS, {xmm(5), xmm(3)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(1), xmm(0)});
        op(ZYDIS_MNEMONIC_MOVLHPS, {xmm(0), xmm(2)});
        op(ZYDIS_MNEMONIC_MOVHLPS, {xmm(2), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(3), xmm(4)});
        op(ZYDIS_MNEMONIC_MOVLHPS, {xmm(4), xmm(5)});
        op(ZYDIS_MNEMONIC_MOVHLPS, {xmm(5), xmm(3)});
        int offset = 0;
        for (const int x : {0, 2, 4, 5}) { op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, offset, 16), xmm(x)}); offset += 16; }
        a.ret();
    }
    // void transform(float4* out, const float4x4* m, const float4* in, int count): out = x * m[0] + y * m[1] + z * m[2] + w * m[3]
    void transform() {
        begin("transform");
        a.push(ebx);
        op(ZYDIS_MNEMONIC_MOV, {eax, arg(1)});
        op(ZYDIS_MNEMONIC_MOV, {edx, arg(2)});
        op(ZYDIS_MNEMONIC_MOV, {ecx, arg(3)});
        op(ZYDIS_MNEMONIC_MOV, {ebx, arg(4)});
        for (int n = 0; n < 4; ++n) op(ZYDIS_MNEMONIC_MOVUPS, {xmm(4 + n), mem(edx, 16 * n, 16)});
        a.label("transform_again");
        for (int n = 0; n < 4; ++n) {
            op(ZYDIS_MNEMONIC_MOVSS, {xmm(n), mem(ecx, 4 * n)});
            splat(n, 0);
            op(ZYDIS_MNEMONIC_MULPS, {xmm(n), xmm(4 + n)});
            if (n) op(ZYDIS_MNEMONIC_ADDPS, {xmm(0), xmm(n)});
        }
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(eax, 0, 16), xmm(0)});
        op(ZYDIS_MNEMONIC_ADD, {ecx, imm(16)});
        op(ZYDIS_MNEMONIC_ADD, {eax, imm(16)});
        op(ZYDIS_MNEMONIC_DEC, {ebx});
        a.jcc(5, "transform_again");
        a.op(ZYDIS_MNEMONIC_POP, {ebx});
        a.ret();
    }
    // float normalise(float4* v): v = v / |v| over the first three, through rsqrtss; the square of the length comes back in st0
    void normalise() {
        begin("normalise");
        take({ecx});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(0), mem(ecx, 0, 16)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(1), xmm(0)});
        op(ZYDIS_MNEMONIC_MULPS, {xmm(1), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(2), xmm(1)});
        splat(2, 1);
        op(ZYDIS_MNEMONIC_ADDSS, {xmm(2), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVHLPS, {xmm(1), xmm(1)});
        op(ZYDIS_MNEMONIC_ADDSS, {xmm(1), xmm(2)});
        op(ZYDIS_MNEMONIC_MOVSS, {absolute(simd_guest::kTemporary), xmm(1)});
        op(ZYDIS_MNEMONIC_RSQRTSS, {xmm(1), xmm(1)});
        splat(1, 0);
        op(ZYDIS_MNEMONIC_MULPS, {xmm(0), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(ecx, 0, 16), xmm(0)});
        a.raw({0xD9, 0x05}); a.word(simd_guest::kTemporary);                // fld dword [kTemporary]
        a.ret();
    }
    // void select(float4* out, const float4* a, const float4* b): the smaller, by a mask; -|a|; 1 / b. Returns which of a are smaller.
    void select() {
        begin("select");
        take({edx, eax, ecx});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(6), mem(eax, 0, 16)});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(7), mem(ecx, 0, 16)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(3), xmm(6)});
        op(ZYDIS_MNEMONIC_CMPPS, {xmm(3), xmm(7), imm(1)});
        op(ZYDIS_MNEMONIC_MOVMSKPS, {eax, xmm(3)});
        op(ZYDIS_MNEMONIC_MOVAPS, {xmm(4), xmm(6)});
        op(ZYDIS_MNEMONIC_ANDPS, {xmm(4), xmm(3)});
        op(ZYDIS_MNEMONIC_ANDNPS, {xmm(3), xmm(7)});
        op(ZYDIS_MNEMONIC_ORPS, {xmm(3), xmm(4)});
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, 0, 16), xmm(3)});
        op(ZYDIS_MNEMONIC_ORPS, {xmm(6), absolute(simd_guest::kSignMask, 16)});
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, 16, 16), xmm(6)});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(5), absolute(simd_guest::kOnes, 16)});
        op(ZYDIS_MNEMONIC_DIVPS, {xmm(5), xmm(7)});
        op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, 32, 16), xmm(5)});
        a.ret();
    }
    // int order(float a, float b): 1 less, 2 equal, 4 greater, 8 none of them, by comiss and jumps; and 256 when one is a NaN, by ucomiss and setp
    void order() {
        begin("order");
        op(ZYDIS_MNEMONIC_MOVSS, {xmm(3), arg(0)});
        op(ZYDIS_MNEMONIC_XOR, {eax, eax});
        op(ZYDIS_MNEMONIC_UCOMISS, {xmm(3), arg(1)});
        a.raw({0x0F, 0x9A, 0xC4});                                          // setp ah
        op(ZYDIS_MNEMONIC_MOV, {ecx, imm(8)});
        op(ZYDIS_MNEMONIC_COMISS, {xmm(3), arg(1)});
        a.jcc(0xA, "order_end");                                            // jp
        op(ZYDIS_MNEMONIC_MOV, {ecx, imm(1)});
        a.jcc(0x2, "order_end");                                            // jb
        op(ZYDIS_MNEMONIC_MOV, {ecx, imm(4)});
        a.jcc(0x7, "order_end");                                            // ja
        op(ZYDIS_MNEMONIC_MOV, {ecx, imm(2)});
        a.label("order_end");
        op(ZYDIS_MNEMONIC_OR, {eax, ecx});
        a.ret();
    }
    // void with_mode(uint32_t mxcsr, float a, float b): out = a * b, a / b, a + b, (int)a, MXCSR; and a * b again with the default
    void with_mode() {
        begin("with_mode");
        op(ZYDIS_MNEMONIC_MOV, {ecx, imm(simd_guest::kOut)});
        op(ZYDIS_MNEMONIC_LDMXCSR, {arg(0)});
        const ZydisMnemonic operations[] = {ZYDIS_MNEMONIC_MULSS, ZYDIS_MNEMONIC_DIVSS, ZYDIS_MNEMONIC_ADDSS};
        for (int n = 0; n < 3; ++n) {
            op(ZYDIS_MNEMONIC_MOVSS, {xmm(n), arg(1)});
            op(operations[n], {xmm(n), arg(2)});
            op(ZYDIS_MNEMONIC_MOVSS, {mem(ecx, 4 * n), xmm(n)});
        }
        op(ZYDIS_MNEMONIC_CVTSS2SI, {eax, arg(1)});
        op(ZYDIS_MNEMONIC_MOV, {mem(ecx, 12), eax});
        op(ZYDIS_MNEMONIC_STMXCSR, {mem(ecx, 16)});
        op(ZYDIS_MNEMONIC_LDMXCSR, {absolute(simd_guest::kMxcsrDefault)});
        op(ZYDIS_MNEMONIC_MOVSS, {xmm(0), arg(1)});
        op(ZYDIS_MNEMONIC_MULSS, {xmm(0), arg(2)});
        op(ZYDIS_MNEMONIC_MOVSS, {mem(ecx, 20), xmm(0)});
        a.ret();
    }
    // void mix(int16_t* out, const int16_t* a, const int16_t* b, const int16_t volumes[4], int quarter): out = (a * va + b * vb) >> 14, clamped
    void mix() {
        begin("mix");
        a.push(esi);
        a.push(edi);
        const struct { Operand r; int n; } arguments[] = {{edi, 0}, {esi, 1}, {edx, 2}, {eax, 3}, {ecx, 4}};
        for (const auto& r : arguments) op(ZYDIS_MNEMONIC_MOV, {r.r, arg(2 + r.n)});
        op(ZYDIS_MNEMONIC_MOVQ, {mm(7), mem(eax, 0, 8)});
        a.label("mix_again");
        op(ZYDIS_MNEMONIC_MOVQ, {mm(0), mem(esi, 0, 8)});
        op(ZYDIS_MNEMONIC_MOVQ, {mm(1), mem(edx, 0, 8)});
        op(ZYDIS_MNEMONIC_MOVQ, {mm(2), mm(0)});
        op(ZYDIS_MNEMONIC_PUNPCKLWD, {mm(0), mm(1)});
        op(ZYDIS_MNEMONIC_PUNPCKHWD, {mm(2), mm(1)});
        op(ZYDIS_MNEMONIC_PMADDWD, {mm(0), mm(7)});
        op(ZYDIS_MNEMONIC_PMADDWD, {mm(2), mm(7)});
        op(ZYDIS_MNEMONIC_PSRAD, {mm(0), imm(14)});
        op(ZYDIS_MNEMONIC_PSRAD, {mm(2), imm(14)});
        op(ZYDIS_MNEMONIC_PACKSSDW, {mm(0), mm(2)});
        op(ZYDIS_MNEMONIC_MOVNTQ, {mem(edi, 0, 8), mm(0)});
        for (const Operand& r : {esi, edx, edi}) op(ZYDIS_MNEMONIC_ADD, {r, imm(8)});
        op(ZYDIS_MNEMONIC_DEC, {ecx});
        a.jcc(5, "mix_again");
        op(ZYDIS_MNEMONIC_EMMS);
        a.op(ZYDIS_MNEMONIC_POP, {edi});
        a.op(ZYDIS_MNEMONIC_POP, {esi});
        a.ret();
    }
    // void draw(uint8_t* screen, const uint8_t* picture, int eighths): writes the bytes that are not 0. Returns the mask of the last eight.
    void draw() {
        begin("draw");
        a.push(edi);
        op(ZYDIS_MNEMONIC_MOV, {edi, arg(1)});
        op(ZYDIS_MNEMONIC_MOV, {edx, arg(2)});
        op(ZYDIS_MNEMONIC_MOV, {ecx, arg(3)});
        op(ZYDIS_MNEMONIC_PXOR, {mm(6), mm(6)});
        op(ZYDIS_MNEMONIC_PCMPEQB, {mm(7), mm(7)});
        a.label("draw_again");
        op(ZYDIS_MNEMONIC_MOVQ, {mm(3), mem(edx, 0, 8)});
        op(ZYDIS_MNEMONIC_MOVQ, {mm(4), mm(3)});
        op(ZYDIS_MNEMONIC_PCMPEQB, {mm(4), mm(6)});
        op(ZYDIS_MNEMONIC_PXOR, {mm(4), mm(7)});
        op(ZYDIS_MNEMONIC_MASKMOVQ, {mm(3), mm(4)});
        op(ZYDIS_MNEMONIC_PMOVMSKB, {eax, mm(4)});
        op(ZYDIS_MNEMONIC_ADD, {edi, imm(8)});
        op(ZYDIS_MNEMONIC_ADD, {edx, imm(8)});
        op(ZYDIS_MNEMONIC_DEC, {ecx});
        a.jcc(5, "draw_again");
        op(ZYDIS_MNEMONIC_EMMS);
        a.op(ZYDIS_MNEMONIC_POP, {edi});
        a.ret();
    }
    // float after_media(int n, float f): 4 n + f, the product on mm registers and the sum on the x87 unit
    void after_media() {
        begin("after_media");
        op(ZYDIS_MNEMONIC_MOVD, {mm(6), arg(0)});
        op(ZYDIS_MNEMONIC_MOV, {eax, arg(0)});
        op(ZYDIS_MNEMONIC_MOVD, {mm(2), eax});
        op(ZYDIS_MNEMONIC_PADDD, {mm(2), mm(6)});
        op(ZYDIS_MNEMONIC_PSLLD, {mm(2), imm(1)});
        op(ZYDIS_MNEMONIC_MOVD, {eax, mm(2)});
        op(ZYDIS_MNEMONIC_MOVD, {absolute(simd_guest::kTemporary), mm(2)});
        op(ZYDIS_MNEMONIC_EMMS);
        a.raw({0xDB, 0x05}); a.word(simd_guest::kTemporary);                // fild dword [kTemporary]
        a.raw({0xD8, 0x44, 0x24, 0x08});                                    // fadd dword [esp + 8]
        a.ret();
    }
    // void media_state(uint8_t* images): the environment of the x87 unit with two values on its stack; after an instruction on mm registers; after emms; and then again
    // with two values, after cvtps2pi, and after cvtpi2ps from a register and from memory
    void media_state() {
        begin("media_state");
        take({ecx});
        const auto two = [&] { a.raw({0xDB, 0xE3, 0xD9, 0xE8, 0xD9, 0xE8}); };                    // fninit; fld1; fld1
        const auto look = [&](int n) { a.raw({0xD9, 0x71, 28 * n}); };                               // fnstenv [ecx + 28 n]
        two(); look(0);
        op(ZYDIS_MNEMONIC_PXOR, {mm(1), mm(1)}); look(1);
        op(ZYDIS_MNEMONIC_EMMS); look(2);
        two(); op(ZYDIS_MNEMONIC_CVTPS2PI, {mm(0), xmm(0)}); look(3);
        two(); op(ZYDIS_MNEMONIC_CVTPI2PS, {xmm(0), mm(0)}); look(4);
        two(); op(ZYDIS_MNEMONIC_CVTPI2PS, {xmm(0), absolute(simd_guest::kOnes, 8)}); a.raw({0xD9, 0xB1}); a.word(28 * 5);       // fnstenv [ecx + 140]
        a.raw({0xDB, 0xE3});
        a.ret();
    }
    // void turn(uint8_t* registers): each of the sixteen registers goes to the place of the next
    void turn() {
        begin("turn");
        take({ecx});
        for (int n = 0; n < 8; ++n) op(ZYDIS_MNEMONIC_MOVUPS, {xmm(n), mem(ecx, 16 * n, 16)});
        for (int n = 0; n < 8; ++n) op(ZYDIS_MNEMONIC_MOVQ, {mm(n), mem(ecx, 128 + 8 * n, 8)});
        for (int n = 0; n < 8; ++n) op(ZYDIS_MNEMONIC_MOVUPS, {mem(ecx, 16 * ((n + 1) % 8), 16), xmm(n)});
        for (int n = 0; n < 8; ++n) op(ZYDIS_MNEMONIC_MOVQ, {mem(ecx, 128 + 8 * ((n + 1) % 8), 8), mm(n)});
        op(ZYDIS_MNEMONIC_EMMS);
        a.ret();
    }
    // void chip(uint32_t registers): loads and stores where memory is a chip
    void chip() {
        begin("chip");
        a.push(edi);
        op(ZYDIS_MNEMONIC_MOV, {ecx, arg(1)});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(0), mem(ecx, 0, 16)});
        op(ZYDIS_MNEMONIC_MOVNTPS, {mem(ecx, 0x20, 16), xmm(0)});
        op(ZYDIS_MNEMONIC_MOVQ, {mm(0), mem(ecx, 4, 8)});
        op(ZYDIS_MNEMONIC_MOVNTQ, {mem(ecx, 0x30, 8), mm(0)});
        op(ZYDIS_MNEMONIC_MOVSS, {xmm(1), mem(ecx, 8)});
        op(ZYDIS_MNEMONIC_MOVSS, {mem(ecx, 0x38), xmm(1)});
        op(ZYDIS_MNEMONIC_MOVD, {mem(ecx, 0x3C), mm(0)});
        op(ZYDIS_MNEMONIC_MOVUPS, {xmm(2), absolute(simd_guest::kChip, 16)});
        op(ZYDIS_MNEMONIC_MOVHPS, {mem(ecx, 0x40, 8), xmm(2)});
        op(ZYDIS_MNEMONIC_MOV, {edi, ecx});
        op(ZYDIS_MNEMONIC_ADD, {edi, imm(0x48)});
        op(ZYDIS_MNEMONIC_PCMPEQB, {mm(1), mm(1)});
        op(ZYDIS_MNEMONIC_PSRLQ, {mm(1), imm(40)});                          // the lowest three bytes
        op(ZYDIS_MNEMONIC_MASKMOVQ, {mm(0), mm(1)});
        op(ZYDIS_MNEMONIC_EMMS);
        a.op(ZYDIS_MNEMONIC_POP, {edi});
        a.ret();
    }

    void all() {
        transpose_halves();
        transpose_unpacked();
        transform();
        normalise();
        select();
        order();
        with_mode();
        mix();
        draw();
        after_media();
        media_state();
        turn();
        chip();
    }
};

template <class Begin> void programs(Asm& a, Begin begin) { Programs{a, begin}.all(); }

}  // namespace x86_test
