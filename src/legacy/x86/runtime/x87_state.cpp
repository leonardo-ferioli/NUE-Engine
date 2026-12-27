// The unit as a whole: fxam, fninit, fnclex, and the images of fnstenv, fnsave and fxsave in 32-bit protected mode.
//
// Instruction, data and opcode fields are 0: no program of a console reads them, and keeping them would cost every x87 instruction a store.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace {

void put16(uint8_t* at, unsigned v) { const uint16_t w = uint16_t(v); std::memcpy(at, &w, 2); }
void put32(uint8_t* at, uint32_t v) { std::memcpy(at, &v, 4); }
uint32_t get32(const uint8_t* at) { uint32_t v; std::memcpy(&v, at, 4); return v; }

// An mm register is the significand of its x87 register, with an exponent of ones.
X87Tbyte contents(const X86Context& ctx, unsigned n) { return ctx.fmmx ? X87Tbyte{ctx.st[n].mm, 0xFFFF} : tbyte(number(ctx, n)); }

// Two bits for each register by its physical number: 0 a number, 1 zero, 2 infinity, NaN or an mm value, 3 empty.
unsigned tags(const X86Context& ctx) {
    unsigned t = 0;
    for (unsigned n = 0; n < 8; ++n) {
        unsigned tag = 3;
        if (!(ctx.fempty >> n & 1)) {
            const Number::Kind kind = ctx.fmmx ? Number::NaN : number(ctx, n).kind;
            tag = kind == Number::Finite ? 0 : kind == Number::Zero ? 1 : 2;
        }
        t |= tag << 2 * n;
    }
    return t;
}

// The upper halves of the first three words and of the last selector read as ones; in the 16-bit form there are none.
void write_environment(const X86Context& ctx, uint8_t* image, bool words) {
    if (words) {
        std::memset(image, 0, 14);
        put16(image, ctx.fcw);
        put16(image + 2, x87_fnstsw(ctx));
        put16(image + 4, tags(ctx));
        return;
    }
    std::memset(image, 0, 28);
    put32(image, 0xFFFF0000u | ctx.fcw);
    put32(image + 4, 0xFFFF0000u | x87_fnstsw(ctx));
    put32(image + 8, 0xFFFF0000u | tags(ctx));
    put32(image + 24, 0xFFFF0000u);
}

void set_control_and_status(X86Context& ctx, unsigned control, unsigned status) {
    ctx.fcw = uint16_t((control & 0x1F3F) | 0x0040);
    ctx.ftop = uint8_t(status >> 11 & 7);
    ctx.fsw = uint16_t(status & (X87_EXCEPTIONS | X87_SF | X87_CC));
    x87_summary(ctx);
}
void read_environment(X86Context& ctx, const uint8_t* image, bool words) {
    const unsigned step = words ? 2 : 4, t = x87_word(image, 2 * step);
    set_control_and_status(ctx, x87_word(image, 0), x87_word(image, step));
    ctx.fempty = 0;
    for (unsigned n = 0; n < 8; ++n) if ((t >> 2 * n & 3) == 3) ctx.fempty = uint8_t(ctx.fempty | 1u << n);      // the other three are worked out again when asked for
}

// The registers of an image, st0 first, `stride` bytes apart. With every exponent all ones and none empty they are mm values.
void read_registers(X86Context& ctx, const uint8_t* at, unsigned stride) {
    bool media = ctx.ftop == 0 && ctx.fempty == 0;
    for (unsigned i = 0; i < 8; ++i) media = media && x87_word(at, i * stride + 8) == 0xFFFF;
    ctx.fint = 0;
    ctx.fmmx = media;
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned n = x87_index(ctx, i);
        X87Tbyte v;
        std::memcpy(&v.lo, at + i * stride, 8);
        v.hi = x87_word(at, i * stride + 8);
        put(ctx, n, number(v));
        if (media) ctx.st[n].mm = v.lo;
    }
}
void write_registers(const X86Context& ctx, uint8_t* at, unsigned stride) {
    for (unsigned i = 0; i < 8; ++i) {
        const X87Tbyte v = contents(ctx, x87_index(ctx, i));
        std::memcpy(at + i * stride, &v.lo, 8);
        put16(at + i * stride + 8, v.hi);
    }
}

}  // namespace

// C3 C2 C0: 001 NaN, 010 a number, 011 infinity, 100 zero, 101 empty. 110 is for denormals of the 80-bit format, which a double cannot be. C1 is the sign, also of an
// empty register.
void x87_fxam(X86Context& ctx) {
    const Number v = number(ctx, ctx.ftop);
    unsigned cc = v.negative ? X87_C1 : 0;
    if (ctx.fempty >> ctx.ftop & 1) cc |= X87_C3 | X87_C0;
    else switch (v.kind) {
    case Number::NaN: cc |= X87_C0; break;
    case Number::Finite: cc |= X87_C2; break;
    case Number::Infinite: cc |= X87_C2 | X87_C0; break;
    case Number::Zero: cc |= X87_C3; break;
    }
    x87_set_cc(ctx, cc);
}

void x87_fninit(X86Context& ctx) {
    ctx.fcw = 0x037F;
    ctx.fsw = 0;
    ctx.ftop = 0;
    ctx.fempty = 0xFF;
    ctx.fint = 0;
    ctx.fmmx = 0;
}
void x87_fnclex(X86Context& ctx) { ctx.fsw = uint16_t(ctx.fsw & X87_CC); }

void x87_fnstenv(X86Context& ctx, uint8_t* image, unsigned bytes) {
    write_environment(ctx, image, bytes == 14);
    ctx.fcw |= X87_EXCEPTIONS;                                             // and every exception is masked from here on
    x87_summary(ctx);
}
void x87_fldenv(X86Context& ctx, const uint8_t* image, unsigned bytes) { read_environment(ctx, image, bytes == 14); }
void x87_fnsave(X86Context& ctx, uint8_t* image, unsigned bytes) {
    const unsigned head = bytes - 80;
    write_environment(ctx, image, head == 14);
    write_registers(ctx, image + head, 10);
    x87_fninit(ctx);
}
void x87_frstor(X86Context& ctx, const uint8_t* image, unsigned bytes) {
    const unsigned head = bytes - 80;
    read_environment(ctx, image, head == 14);
    read_registers(ctx, image + head, 10);
}

void x87_fxsave(const X86Context& ctx, uint8_t* image) {
    std::memset(image, 0, kFxsaveBytes);
    put16(image, ctx.fcw);
    put16(image + 2, x87_fnstsw(ctx));
    image[4] = uint8_t(~ctx.fempty);                                        // one bit: not empty
    put32(image + 0x18, ctx.mxcsr);
    put32(image + 0x1C, 0xFFBF);                                            // the bits of MXCSR that this processor has: no denormals-are-zero
    write_registers(ctx, image + 0x20, 16);
    std::memcpy(image + 0xA0, ctx.xmm, sizeof(ctx.xmm));
}
void x87_fxrstor(X86Context& ctx, const uint8_t* image) {
    set_control_and_status(ctx, x87_word(image, 0), x87_word(image, 2));
    ctx.fempty = uint8_t(~image[4]);
    read_registers(ctx, image + 0x20, 16);
    std::memcpy(ctx.xmm, image + 0xA0, sizeof(ctx.xmm));
    x86_ldmxcsr(ctx, get32(image + 0x18));
}

}  // namespace nue::legacy::x86
