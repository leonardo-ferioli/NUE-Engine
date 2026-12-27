// The x87 family (src/legacy/x64/recomp/emit_x87.cpp). The encodings are regular, a byte from D8 to DF and a modrm byte, so the cases go through them by number, and an assembler has
// nothing to choose. run_cases.cpp gives the unit's own state: registers with every kind of value, stacks that are full or empty, and each rounding and precision.
#include "cases.hpp"

namespace nue::x64test {
namespace {

// What no processor calculates exactly: compared to 2^-48.
CaseOptions near_enough() { CaseOptions o; o.estimate = true; return o; }

void in_memory(Cases& c, uint8_t opcode, unsigned reg) { c.bytes({opcode, uint8_t(0x43 | reg << 3), 0x40}); }                          // [rbx + 0x40]
void in_memory_16(Cases& c, uint8_t opcode, unsigned reg) { c.bytes({0x66, opcode, uint8_t(0x43 | reg << 3), 0x40}); }                // the same, operand size prefix
void with_index(Cases& c, uint8_t opcode, unsigned reg) { c.bytes({0x42, opcode, uint8_t(0x44 | reg << 3), 0xE3, 0x10}); }            // [rbx + r12 * 8 + 0x10]
void on_stack(Cases& c, uint8_t opcode, unsigned first) { for (const unsigned i : {0u, 1u, 2u, 7u}) c.bytes({opcode, uint8_t(first + i)}); }      // st(0) st(1) st(2) st(7)

}  // namespace

void add_cases(Cases& c) {
    // fadd fmul fcom fcomp fsub fsubr fdiv fdivr with a float, a double, and integers of 32 and 16 bits
    for (const unsigned opcode : {0xD8u, 0xDCu, 0xDAu, 0xDEu}) for (unsigned reg = 0; reg < 8; ++reg) { in_memory(c, uint8_t(opcode), reg); if (reg % 3 == 0) with_index(c, uint8_t(opcode), reg); }
    for (unsigned first = 0xC0; first < 0x100; first += 8) {
        on_stack(c, 0xD8, first);                      // the same with st(i)
        on_stack(c, 0xDC, first);                      // st(i) gets the result; D0 and D8 are second encodings of fcom and fcomp
        if (first != 0xD8) on_stack(c, 0xDE, first);   // and st(0) goes; D0 is one more fcomp
    }
    c.bytes({0xDE, 0xD9});                             // fcompp
    c.bytes({0xDA, 0xE9});                             // fucompp
    on_stack(c, 0xDD, 0xE0);                           // fucom
    on_stack(c, 0xDD, 0xE8);                           // fucomp
    for (const unsigned opcode : {0xDBu, 0xDFu}) for (const unsigned first : {0xE8u, 0xF0u}) on_stack(c, uint8_t(opcode), first);       // fucomi fcomi fucomip fcomip
    for (const unsigned opcode : {0xDAu, 0xDBu}) for (unsigned first = 0xC0; first < 0xE0; first += 8) on_stack(c, uint8_t(opcode), first);      // fcmovb e be u, nb ne nbe nu

    for (const unsigned reg : {0u, 2u, 3u}) { in_memory(c, 0xD9, reg); in_memory(c, 0xDD, reg); with_index(c, 0xD9, reg); with_index(c, 0xDD, reg); }      // fld fst fstp, float and double
    for (const unsigned reg : {5u, 7u}) { in_memory(c, 0xDB, reg); with_index(c, 0xDB, reg); }                                           // fld fstp, 80 bits
    for (const unsigned reg : {0u, 1u, 2u, 3u}) { in_memory(c, 0xDB, reg); in_memory(c, 0xDF, reg); with_index(c, 0xDB, reg); }        // fild fisttp fist fistp, 32 and 16 bits
    for (const unsigned reg : {5u, 7u, 4u, 6u}) in_memory(c, 0xDF, reg);                                                                  // fild fistp of 64 bits, fbld, fbstp
    in_memory(c, 0xDD, 1);                                                                                                                 // fisttp of 64 bits
    on_stack(c, 0xD9, 0xC0);                           // fld
    on_stack(c, 0xDD, 0xD0);                           // fst
    on_stack(c, 0xDD, 0xD8);                           // fstp
    on_stack(c, 0xDF, 0xD0);                           // fstp, two more encodings
    on_stack(c, 0xDF, 0xD8);
    on_stack(c, 0xD9, 0xC8);                           // fxch
    on_stack(c, 0xDD, 0xC8);                           // fxch, two more
    on_stack(c, 0xDF, 0xC8);
    on_stack(c, 0xDD, 0xC0);                           // ffree
    on_stack(c, 0xDF, 0xC0);                           // ffreep

    for (const unsigned second : {0xE0u, 0xE1u, 0xE4u, 0xE5u,                                    // fchs fabs ftst fxam
                                  0xE8u, 0xE9u, 0xEAu, 0xEBu, 0xECu, 0xEDu, 0xEEu,               // fld1 fldl2t fldl2e fldpi fldlg2 fldln2 fldz
                                  0xF4u, 0xF5u, 0xF6u, 0xF7u, 0xF8u, 0xFAu, 0xFCu, 0xFDu,        // fxtract fprem1 fdecstp fincstp fprem fsqrt frndint fscale
                                  0xD0u})                                                        // fnop
        c.bytes({0xD9, uint8_t(second)});
    for (const unsigned second : {0xF0u, 0xF1u, 0xF2u, 0xF3u, 0xF9u, 0xFBu, 0xFEu, 0xFFu})       // f2xm1 fyl2x fptan fpatan fyl2xp1 fsincos fsin fcos
        c.bytes({0xD9, uint8_t(second)}, near_enough());

    in_memory(c, 0xD9, 5);                             // fldcw
    in_memory(c, 0xD9, 7);                             // fnstcw
    in_memory(c, 0xDD, 7);                             // fnstsw
    c.bytes({0xDF, 0xE0});                             // fnstsw ax
    c.bytes({0xDB, 0xE2});                             // fnclex
    c.bytes({0xDB, 0xE3});                             // fninit
    c.bytes({0x9B});                                   // fwait
    for (const unsigned second : {0xE0u, 0xE1u, 0xE4u}) c.bytes({0xDB, uint8_t(second)});        // fneni fndisi fnsetpm: orders to the first two of the line, nothing since
    for (const unsigned reg : {4u, 6u}) { in_memory(c, 0xD9, reg); in_memory_16(c, 0xD9, reg); in_memory(c, 0xDD, reg); in_memory_16(c, 0xDD, reg); }      // fldenv fnstenv, frstor fnsave
}

}  // namespace nue::x64test
