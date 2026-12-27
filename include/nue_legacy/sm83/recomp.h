// Included by every file that nue_sm83_recomp writes: the words that the generated code is written in.
//
// A function is a run of instructions of one bank in one window, in the order of their addresses. Every instruction has two labels: `L_` is where control inside the function arrives, and looks at the time
// first; `E_` is where the function is entered, and does not, so that a call always runs at least one instruction, also with deadline 0 (exactly one then: what EI and the tests need).
//
//   void sm83_b000_0150(Context& c) {                        bank 000, addresses 0150 to 01FF
//       switch (c.pc) { case 0x0150: goto E_0150; case 0x0153: goto E_0153; ... default: step(c); return; }
//   L_0150: SM83_BOUNDARY(0x0150)
//   E_0150: { tick(c, 2); ops::cp(c, 0x1D); }                                                     // CP A,1D
//   L_0152: SM83_BOUNDARY(0x0152)
//   E_0152: { tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); goto L_015B; } }                     // JR NZ,015B
//   L_0154: SM83_BOUNDARY(0x0154)
//   E_0154: { tick(c, 1); set_hl(c, ...); }
//   ...
//   E_0160: { tick(c, 4); ops::push(c, 0x0163); SM83_LEAVE(0x4A20) }                              // CALL 4A20
//   E_0163: { tick(c, 1); const uint16_t to = ops::pop(c); tick(c, 1); SM83_LEAVE(to) }           // RET
//   }
//
// What each instruction becomes, with the machine cycle of every access: src/legacy/sm83/emit/instruction.hpp.
#pragma once

#include "nue_legacy/sm83/ops.hpp"
#include "nue_legacy/sm83/run.hpp"

using namespace nue::legacy::sm83;           // generated files contain nothing but generated code

#define SM83_BOUNDARY(at) if (c.now >= c.deadline) { c.pc = uint16_t(at); return; }
#define SM83_LEAVE(to) { c.pc = uint16_t(to); return; }
// In code that was translated from memory, after a write that may have hit it: `next` is the instruction after the write.
#define SM83_STILL_THERE(block, begin, next) if (!ram_same(c, block, uint16_t(begin))) SM83_LEAVE(next)
