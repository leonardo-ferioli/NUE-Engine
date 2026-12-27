// Small programs for the SM83, each about one thing that is hard to translate, with what they leave behind. Written for NUE; no game code. The results were computed by a model of the processor in Python
// (research of this module) that is not the interpreter: it was written from the documentation and agrees with the 500,000 vectors of SingleStepTests/sm83 (MIT, f9c3021), bus included.
//
// Conditions: 64 KiB of ROM with a mapper whose bank register is at 2000-2FFF (bank 0 allowed, 1 at the start), memory from 8000 up flat and zero, registers 0 but pc = 0100 and sp. `request`: a bit of IF
// set at the first instruction that begins at or after that machine cycle. The program is over when pc is at its last JR to itself, after `cycles`.
#pragma once

#include <cstdint>

namespace nue::legacy::sm83::test {

struct Guest {
    const char* name;
    const char* source;                              // for assembler.hpp
    uint16_t sp;                                     // at the start
    struct { unsigned cycle; uint8_t bits; } request;
    // At the end:
    uint16_t af, bc, de, hl, end_sp, pc;
    uint8_t ime, bank;
    unsigned instructions, cycles;                   // machine cycles
    const char* memory;                              // every byte from 8000 up that is not zero, IE apart
    uint64_t rom, bus;                               // FNV-1a of the ROM, and of what the bus did: four bytes for each machine cycle (0 nothing, 1 read, 2 write; address low, high; value)
};

inline const Guest kGuests[] = {
// E * D into HL by shift and add
{"multiply", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD DE,B70D
CALL mul
end:
JR end
mul:
LD HL,0000
LD C,D
LD D,L
LD A,E
next:
SRL A
JR NC,skip
LD B,D
ADD HL,BC
skip:
SLA C
RL D
AND A,A
JR NZ,next
RET
)",
 0x0000, {0, 0x00}, 0x00A0, 0x0570, 0x0B0D, 0x094B, 0xFFFE, 0x0159, 0, 1, 39, 83, "FFFC=59 FFFD=01", 0x877D980ED9366863ull, 0x195B434B94EFF889ull},
// 4 digits plus 4 digits with DAA, then minus
{"bcd", R"(
@0:0100
JP main
@0:0150
main:
LD A,95
ADD A,27
DAA
LD L,A
LD A,48
ADC A,36
DAA
LD H,A
LD A,L
SUB A,48
DAA
LD E,A
LD A,H
SBC A,17
DAA
LD D,A
PUSH AF
POP BC
end:
JR end
)",
 0xDFFE, {0, 0x00}, 0x6740, 0x6740, 0x6774, 0x8522, 0xDFFE, 0x0168, 0, 1, 19, 33, "DFFC=40 DFFD=67", 0x0A1D05343DED1477ull, 0xCB6BA55580B69924ull},
// a trampoline in bank 0 with the bank in B and the address in HL; a second one from inside it; the bank is restored
{"far_call", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD A,01
LDH (80),A
LD (2000),A
LD B,02
LD HL,4000
CALL far
LDH A,(80)
LD E,A
end:
JR end
far:
LDH A,(80)
PUSH AF
LD A,B
LDH (80),A
LD (2000),A
CALL thunk
POP AF
LDH (80),A
LD (2000),A
RET
thunk:
JP HL
@2:4000
LD C,22
LD B,03
LD HL,4000
CALL far
INC C
RET
@3:4000
LD A,C
ADD A,11
LD C,A
RET
)",
 0x0000, {0, 0x00}, 0x0100, 0x0334, 0x0001, 0x4000, 0xFFFE, 0x0165, 0, 1, 42, 129, "FF80=01 FFF2=73 FFF3=01 FFF5=02 FFF6=0A FFF7=40 FFF8=73 FFF9=01 FFFB=01 FFFC=62 FFFD=01", 0xDEA71E6E9A213421ull, 0x5674ED4A19C547E6ull},
// RST 28 with the table after it: pops the return address, never comes back there
{"table", R"(
@0:0028
ADD A,A
POP HL
LD E,A
LD D,00
ADD HL,DE
LD A,(HL+)
LD H,(HL)
LD L,A
JP HL
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD A,02
RST 28
DW one,two,three
one:
LD B,11
JR end
two:
LD B,22
JR end
three:
LD B,33
end:
JR end
)",
 0x0000, {0, 0x00}, 0x6400, 0x3300, 0x0004, 0x0164, 0xFFFE, 0x0166, 0, 1, 14, 30, "FFFC=56 FFFD=01", 0xCF60A75DE54A310Bull, 0x930C4EC4EEF6A70Full},
// the callee reads three bytes after the CALL and returns past them
{"inline_arguments", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
CALL take
DB 76,D3,CB
LD E,A
end:
JR end
take:
POP HL
LD A,(HL+)
LD B,A
LD A,(HL+)
LD C,A
LD A,(HL+)
LD D,A
PUSH HL
RET
)",
 0x0000, {0, 0x00}, 0xCB00, 0x76D3, 0xCBCB, 0x0159, 0xFFFE, 0x015A, 0, 1, 13, 34, "FFFC=59 FFFD=01", 0xE6ED7AE16FAD617Aull, 0x88094A31801F313Eull},
// PUSH and RET as a jump; a routine that drops its own return address
{"push_ret", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD HL,there
PUSH HL
RET
LD B,FF
there:
CALL outer
LD C,02
end:
JR end
outer:
CALL inner
LD B,EE
RET
inner:
INC SP
INC SP
LD D,01
RET
)",
 0x0000, {0, 0x00}, 0x0000, 0x0002, 0x0100, 0x015A, 0xFFFE, 0x015F, 0, 1, 12, 42, "FFFA=64 FFFB=01 FFFC=5D FFFD=01", 0xF0C9208E5015B9D1ull, 0xFF44646DE08EEE47ull},
// code copied to C000, run, one operand changed, run again
{"patched_operand", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD HL,source
LD DE,C000
LD C,05
copy:
LD A,(HL+)
LD (DE),A
INC DE
DEC C
JR NZ,copy
LD B,00
CALL C000
LD A,2A
LD (C001),A
CALL C000
end:
JR end
source:
LD A,05
ADD A,B
LD B,A
RET
)",
 0x0000, {0, 0x00}, 0x2F00, 0x2F00, 0xC005, 0x0175, 0xFFFE, 0x016E, 0, 1, 43, 100, "C000=3E C001=2A C002=80 C003=47 C004=C9 FFFC=6E FFFD=01", 0xD003000E59C42AFBull, 0x96E5F69F5BBA937Cull},
// the routine every game copies to FF80: 160 machine cycles of waiting
{"oam_dma_routine", R"(
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD C,80
LD B,0A
LD HL,routine
copy:
LD A,(HL+)
LDH (C),A
INC C
DEC B
JR NZ,copy
CALL FF80
end:
JR end
routine:
LD A,C1
LDH (46),A
LD A,28
wait:
DEC A
JR NZ,wait
RET
)",
 0x0000, {0, 0x00}, 0x00C0, 0x008A, 0x0000, 0x016F, 0xFFFE, 0x0163, 0, 1, 140, 279, "FF46=C1 FF80=3E FF81=C1 FF82=E0 FF83=46 FF84=3E FF85=28 FF86=3D FF87=20 FF88=FD FF89=C9 FFFC=63 FFFD=01", 0x3D39CE55B36D20A3ull, 0x6CA84C38CBBADBD9ull},
// code at 4000 changes the bank it runs from; the next instruction comes from the new bank
{"own_bank_switch", R"(
@0:0100
JP main
@0:0150
main:
LD B,00
LD A,02
JP 4000
end:
JR end
@1:4000
LD (2000),A
LD B,AA
JP end
@2:4000
STOP
STOP
STOP
@2:4003
LD B,BB
JP end
)",
 0x0000, {0, 0x00}, 0x0200, 0xBB00, 0x0000, 0x0000, 0x0000, 0x0157, 0, 2, 7, 22, "", 0x8D9CCFDDAB33FB8Full, 0x5632D3C1A2647E36ull},
// a jump into the operand of an instruction: 3E 04 is LD A,04 from the front and INC B from its second byte
{"overlap", R"(
@0:0100
JP main
@0:0150
main:
LD BC,0000
LD A,00
CALL first
CALL second
end:
JR end
first:
DB 3E
second:
DB 04
LD C,A
RET
)",
 0xDFFE, {0, 0x00}, 0x0400, 0x0104, 0x0000, 0x0000, 0xDFFE, 0x015B, 0, 1, 11, 34, "DFFC=5B DFFD=01", 0xE669AA5471432223ull, 0xF142544760192276ull},
// an instruction whose operand is in the switchable window
{"straddle", R"(
@0:0100
JP main
@0:0150
main:
LD A,03
LD (2000),A
JP 3FFE
@0:3FFE
DB 01,34
@1:4000
DB 56,00,18,FE
@3:4000
DB 12
@3:4001
end:
JR end
)",
 0x0000, {0, 0x00}, 0x0300, 0x1234, 0x0000, 0x0000, 0x0000, 0x4001, 0, 3, 5, 17, "", 0x1A9E40A8D2DFE8BDull, 0x2C87B1B7004322B5ull},
// SP points at a table in ROM and POP reads it; then PUSH fills memory
{"stack_as_data", R"(
@0:0100
JP main
@0:0150
main:
LD (C100),SP
LD SP,words
POP BC
POP DE
POP AF
LD SP,C010
LD HL,A55A
PUSH HL
PUSH HL
PUSH AF
LD HL,SP+01
end:
JR end
words:
DW 1234,5678,9ABF
)",
 0xDFFE, {0, 0x00}, 0x9A00, 0x1234, 0x5678, 0xC00B, 0xC00A, 0x0164, 0, 1, 12, 42, "C00A=B0 C00B=9A C00C=5A C00D=A5 C00E=5A C00F=A5 C100=FE C101=DF", 0x2B76475D75E5196Bull, 0x3493F2D42B04524Cull},
// an interrupt is pending all the time: EI then DI never lets it in, EI then NOP does after the NOP
{"ei_di", R"(
@0:0040
INC B
RETI
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD BC,0000
LD A,01
LDH (FF),A
LDH (0F),A
EI
DI
INC C
EI
INC C
INC C
DI
end:
JR end
)",
 0x0000, {0, 0x00}, 0x0100, 0x0103, 0x0000, 0x0000, 0xFFFE, 0x0163, 0, 1, 15, 35, "FFFC=61 FFFD=01", 0x52BEB0B56D9ACE54ull, 0x29B86620A4FA2005ull},
// HALT with IME set: sleeps until the request at machine cycle 100, the handler runs, execution goes on after the HALT
{"halt", R"(
@0:0050
LD D,A
RETI
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD A,04
LDH (FF),A
EI
NOP
HALT
INC E
end:
JR end
)",
 0x0000, {100, 0x04}, 0x0400, 0x0000, 0x0401, 0x0000, 0xFFFE, 0x015B, 1, 1, 10, 111, "FFFC=5A FFFD=01", 0x2F1D90CE8D2108A7ull, 0x0A10B17119A7CB12ull},
// HALT with IME clear: wakes at the request, no handler, the request stays pending
{"halt_no_ime", R"(
@0:0050
LD D,A
RETI
@0:0100
JP main
@0:0150
main:
LD A,04
LDH (FF),A
HALT
INC E
LDH A,(0F)
end:
JR end
)",
 0x0000, {100, 0x04}, 0x0400, 0x0000, 0x0001, 0x0000, 0x0000, 0x0158, 0, 1, 6, 104, "FF0F=04", 0x010747756FE98E75ull, 0xDB838D0AF3F3D389ull},
// HALT with IME clear and a request pending: the byte after it is read twice
{"halt_bug", R"(
@0:0100
JP main
@0:0150
main:
LD A,01
LDH (FF),A
LDH (0F),A
LD B,00
HALT
INC B
HALT
LD C,41
end:
JR end
)",
 0x0000, {0, 0x00}, 0x0100, 0x0E0E, 0x0000, 0x0000, 0x0000, 0x015D, 0, 1, 11, 21, "FF0F=01", 0x1B6D59F0719F8759ull, 0x72FB8022553F5954ull},
// two requests at once: the lower bit first, the other as soon as the first handler returns
{"priority", R"(
@0:0048
SLA B
INC B
RETI
@0:0058
SLA B
SLA B
RETI
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD B,01
LD A,0A
LDH (FF),A
LDH (0F),A
EI
NOP
NOP
end:
JR end
)",
 0x0000, {0, 0x00}, 0x0A00, 0x0C00, 0x0000, 0x0000, 0xFFFE, 0x015E, 1, 1, 15, 45, "FFFC=5D FFFD=01", 0x7FE4DB1D24E749E2ull, 0x4FFA5013F1B7EA89ull},
// the program writes IF with IME set: the handler runs before the next instruction
{"request_by_hand", R"(
@0:0058
LD D,C
INC B
RETI
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD BC,0000
LD A,08
LDH (FF),A
EI
NOP
INC C
LDH (0F),A
INC C
INC C
end:
JR end
)",
 0x0000, {0, 0x00}, 0x0800, 0x0103, 0x0100, 0x0000, 0xFFFE, 0x0161, 1, 1, 14, 34, "FFFC=5F FFFD=01", 0x814C877735A6198Dull, 0xD2E46255E4D0C9EEull},
// EI, then HALT with a request pending: the handler returns to the HALT, which sleeps until the next request
{"ei_halt", R"(
@0:0040
INC B
RETI
@0:0100
JP main
@0:0150
main:
LD SP,FFFE
LD BC,0000
LD A,01
LDH (FF),A
LDH (0F),A
EI
HALT
INC C
end:
JR end
)",
 0x0000, {100, 0x01}, 0x0100, 0x0201, 0x0000, 0x0000, 0xFFFE, 0x015F, 1, 1, 14, 111, "FFFC=5E FFFD=01", 0xF253BFF1AB4AC9F1ull, 0x37221B230FBD78FFull},
};

}  // namespace nue::legacy::sm83::test
