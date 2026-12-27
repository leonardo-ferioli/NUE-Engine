// From the analysis to C++ (the words of include/nue_legacy/sm83/recomp.h).
#pragma once

#include "analyse/analysis.hpp"

namespace nue::legacy::sm83::recomp {

// Where a jump inside the present function can go by `goto`: the instructions that the function has. The others leave to the run loop.
using Inside = std::set<Location>;

// The statements of one instruction, without its labels and its boundary: "{ tick(c, 2); ops::cp(c, 0x1D); }". T(n): tick(c, n); RD, WR: read and write, one cycle each; PUSH, POP: two.
//
//   LD r,r'  NOP  ALU r  INC r  RLCA..CCF     T(1) op                    LD (n16),SP                        T(3) WR(n16, low) WR(n16 + 1, high)
//   LD r,n8  ALU n8  CB on a register         T(2) op                    LD rr,n16                          T(3) rr = n16
//   LD r,(HL)  LD A,(BC)  ALU (HL)            T(1) op(RD)                INC rr  DEC rr  LD SP,HL  ADD HL    T(2) op
//   LD (HL),r  LD (DE),A                      T(1) WR                    ADD SP,e8  /  LD HL,SP+e8          T(4) op  /  T(3) op
//   LD A,(HL+)  LD (HL-),A                    T(1) access, HL +- 1       PUSH rr  /  POP rr                 T(2) PUSH  /  T(1) POP
//   LD (HL),n8                                T(2) WR                    JR e8  /  JR cc                    T(3) go  /  T(2) if { T(1) go }
//   INC (HL)  DEC (HL)                        T(1) RD op WR              JP n16  /  JP cc                   T(4) go  /  T(3) if { T(1) go }
//   CB on (HL)  /  BIT on (HL)                T(2) RD op WR  /  RD op    JP HL                              T(1) leave
//   LDH A,(n8)  LDH (n8),A                    T(2) RD, WR                CALL n16  /  CALL cc               T(4) PUSH leave  /  T(3) if { T(1) PUSH leave }
//   LDH A,(C)  LDH (C),A                      T(1) RD, WR                RST                                T(2) PUSH leave
//   LD A,(n16)  LD (n16),A                    T(3) RD, WR                RET  /  RET cc                     T(1) POP T(1) leave  /  T(2) if { POP T(1) leave }
//   RETI   as RET, and before leaving: ime = 1, attention                EI    T(1) ei_delay = 1, attention           DI    T(1) ime = 0, ei_delay = 0
//   HALT   T(1) pc = next, halted = 1, attention, return                 STOP  T(1) pc = next, bus.stop, return
//
// `go`: `goto L_XXXX` when the target is inside, else SM83_LEAVE(target). A call always leaves. An instruction whose bytes cross the end of a window is not translated: SM83_LEAVE to its own address, and the
// interpreter reads the operand from what is shown.
std::string emit_instruction(const Location& where, const isa::Instruction& i, const Inside& inside);

// Whether the tool writes C++ for it: the opcode exists and all its bytes are in its window.
bool translated(const Location& where, const isa::Instruction& i);
// Whether control can go on at the next address.
bool goes_on(const isa::Instruction& i);

// The files of the output (config.hpp). False when one cannot be written.
bool write_output(const Config& config, const Analysis& analysis, Problems& problems);

}  // namespace nue::legacy::sm83::recomp
