// The x87 unit (X64Context::st, ftop, ftag, fcw, fsw). MMX, which shares its registers, is in x64_mmx.h. Written with src/legacy/x64/recomp/emit_x87.cpp (package x64-emit-x87).
// Included by x64_context.h, after X64Context and x64_memory.h.
//
// What the bytes mean. st[p] is physical register p; st(i) is st[(ftop + i) & 7], and mm3 is st[3] whatever ftop is.
//   bytes 0 to 7     the significand of the 80-bit format, its leading 1 included; for MMX, the whole register (X64St::mm)
//   bytes 8 and 9    sign (bit 15) and exponent (bits 0 to 14), little-endian: with the first eight, what `fstp tbyte` stores. An MMX instruction that writes a register puts FFFF
//   bytes 10 to 15   0
//   ftop             0 to 7. Every MMX instruction sets it to 0, emms too
//   ftag             bit p: st[p] is in use. What is in a register that is not stays there, as in the processor. An MMX instruction sets it to FF, emms to 0
//   fsw              the exception flags (bits 0 to 5), the stack fault (6), C0 C1 C2 (8 to 10), C3 (14). The top of the stack and the summary bits 7 and 15 are 0 here: they follow
//                    from ftop, and from the flags that fcw does not mask
//   fcw              as fldcw leaves it: bit 6 set, bits 7 and 13 to 15 clear
#ifndef NUE_LEGACY_X64_X87_H
#define NUE_LEGACY_X64_X87_H

#endif  // NUE_LEGACY_X64_X87_H
