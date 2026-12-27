// The string instructions as compilers and hand-written libraries use them.
#pragma once
#include "guest.hpp"

namespace integer_test {
// Loads esi, edi and ecx from arguments, with their old values on the stack: esi at `from`, edi at `to`, ecx at `count` (-1: not used).
inline void string_begin(Guest& a, int from, int to, int count) {
    a.push(esi);
    a.push(edi);
    if (from >= 0) a.mov(esi, mem(esp, 12 + 4 * from));
    if (to >= 0) a.mov(edi, mem(esp, 12 + 4 * to));
    if (count >= 0) a.mov(ecx, mem(esp, 12 + 4 * count));
}
inline void string_end(Guest& a) {
    a.pop(edi);
    a.pop(esi);
    a.ret();
}

inline void add_strings(Guest& a) {
    a.function("fill_over");                                    // (p, n): rep movsb onto the byte behind each: memory fills with the first one
    string_begin(a, 0, 0, 1);
    a.op(ZYDIS_MNEMONIC_INC, {edi});
    a.raw({0xF3, 0xA4});
    string_end(a);
    a.function("copy");                                         // (to, from, n): words, then the rest, as memcpy does
    string_begin(a, 1, 0, 2);
    a.mov(edx, ecx);
    a.op(ZYDIS_MNEMONIC_SHR, {ecx, imm(2)});
    a.raw({0xF3, 0xA5});
    a.mov(ecx, edx);
    a.op(ZYDIS_MNEMONIC_AND, {ecx, imm(3)});
    a.raw({0xF3, 0xA4});
    a.mov(eax, edi);
    string_end(a);
    a.function("copy_down");                                    // (last word of to, last word of from, words): std, as memmove does
    string_begin(a, 1, 0, 2);
    a.raw({0xFD, 0xF3, 0xA5, 0xFC});
    a.mov(eax, esi);
    string_end(a);
    a.function("copy_words");                                   // (to, from, n): rep movsw, with the other prefix, which does the same
    string_begin(a, 1, 0, 2);
    a.raw({0x66, 0xF2, 0xA5});
    a.mov(eax, edi);
    string_end(a);
    a.function("fill");                                         // (to, value, n): stosd, then one stosw and one stosb
    string_begin(a, -1, 0, 2);
    a.mov(eax, mem(esp, 16));
    a.raw({0xF3, 0xAB, 0x66, 0xAB, 0xAA});
    a.mov(eax, edi);
    string_end(a);
    a.function("length");                                       // (text)
    string_begin(a, -1, 0, -1);
    a.raw({0x83, 0xC9, 0xFF, 0x32, 0xC0});                      // or ecx, -1; xor al, al
    a.raw({0xF2, 0xAE, 0xF7, 0xD1, 0x49});                      // repne scasb; not ecx; dec ecx
    a.mov(eax, ecx);
    string_end(a);
    a.function("find_last");                                    // (last byte of the text, n, byte): its address or 0. repne scasb downwards: strrchr
    string_begin(a, -1, 0, 1);
    a.mov(eax, mem(esp, 20));
    a.raw({0xFD, 0xF2, 0xAE, 0xFC});
    a.lea(eax, mem(edi, 1));
    a.jcc(4, "find_last.found");
    a.zero(eax);
    a.label("find_last.found");
    string_end(a);
    a.function("compare");                                      // (a, b, n) as memcmp: -1, 0, 1. With n 0 the flags are those of the xor
    string_begin(a, 0, 1, 2);
    a.zero(eax);
    a.raw({0xF3, 0xA6});
    a.jcc(4, "compare.equal");
    a.raw({0x1B, 0xC0, 0x83, 0xD8, 0xFF});                      // sbb eax, eax; sbb eax, -1
    a.label("compare.equal");
    string_end(a);
    a.function("compare_words");                                // (a, b, n): elements left when they differ. cmpsd
    string_begin(a, 0, 1, 2);
    a.raw({0xF3, 0xA7});
    a.mov(eax, ecx);
    string_end(a);
    a.function("first_equal");                                  // (a, b, n): repne cmpsw: elements left at the first pair that agrees
    string_begin(a, 0, 1, 2);
    a.raw({0x66, 0xF2, 0xA7});
    a.mov(eax, ecx);
    string_end(a);
    a.function("skip");                                         // (p, value, n): repe scasd: elements left
    string_begin(a, -1, 0, 2);
    a.mov(eax, mem(esp, 16));
    a.raw({0xF3, 0xAF});
    a.mov(eax, ecx);
    string_end(a);
    a.function("sum_of_words");                                 // (p, n): lodsw in a loop
    string_begin(a, 0, -1, 1);
    a.zero(edx);
    a.zero(eax);
    a.label("sum_of_words.next");
    a.raw({0x66, 0xAD});
    a.add(edx, eax);
    a.raw({0xE2, int(a.at("sum_of_words.next") - (a.here() + 2)) & 255});
    a.mov(eax, edx);
    string_end(a);
    a.function("step_pairs");                                   // (a, b): cmpsb, then cmpsd: sete of the second and setb of the first
    string_begin(a, 0, 1, -1);
    a.raw({0xA6});
    a.set(2, 1);
    a.raw({0xA7});
    a.set(4, 5);
    a.raw({0x0F, 0xB7, 0xC1});                                  // movzx eax, cx
    string_end(a);
    a.function("from_the_block");                               // (to, n): rep movs from fs:[0x100]
    string_begin(a, -1, 0, 1);
    a.mov(esi, imm(0x100));
    a.raw({0x64, 0xF3, 0xA5});
    a.raw({0x64, 0xAC});                                        // lods byte ptr fs:[esi]
    a.raw({0x0F, 0xB6, 0xC0});
    string_end(a);
}
}  // namespace integer_test
