// Programs that run code in memory, for make_ram.cpp, make_ram_again.cpp and test_ram_guests.cpp. Written for NUE; no game code. What they leave behind was computed by the model of guests.hpp, with the echo of work
// memory added. Conditions as there; the program is over at its last JR to itself.
#pragma once

#include <cstdint>

namespace nue::legacy::sm83::test {

struct MemoryGuest {
    const char* name;
    const char* source;
    // At the end:
    uint16_t af, bc, de, hl;
    unsigned instructions, cycles;
};

inline const MemoryGuest kMemoryGuests[] = {
// A routine in work memory with an operand and the target of a CALL written before each run, and a JP in high memory that goes somewhere else every time. What they call is named nowhere else.
{"patch", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD HL,routine
LD DE,C000
LD B,0D
copy:
LD A,(HL+)
LD (DE),A
INC DE
DEC B
JR NZ,copy
LD DE,0000
LD A,C3
LDH (90),A
LD HL,values
LD C,05
turn:
LD A,(HL+)
LD (C001),A
LD A,(HL+)
LD (C00A),A
PUSH HL
CALL C000
POP HL
LD A,(HL+)
LDH (91),A
LD A,(HL+)
LDH (92),A
PUSH HL
CALL FF90
POP HL
DEC C
JR NZ,turn
end:
JR end
routine:
LD A,00
ADD A,B
LD B,A
CP A,40
JR NC,01
INC D
CALL 0200
RET
values:
DB 05,10
DW left
DB 21,20
DW right
DB 02,10
DW left
DB 60,20
DW right
DB 07,10
DW left
@0:0210
INC E
RET
@0:0220
INC E
INC E
RET
@0:0300
left:
SWAP B
RET
@0:0412
right:
SET 4,B
RET
)", 0x03C0, 0xE900, 0x0107, 0x01AB, 218, 588},

// Code that writes over itself: an opcode and an operand ahead of it, its own first byte, with the stack, with LD (n16),SP and through the echo; put back and run again.
{"over", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD BC,0000
LD DE,0000
CALL put
CALL C100
CALL C100                  ; only the RET that it left
LD A,21
LD (C100),A
LD A,1C
LD (E10C),A
CALL C100
CALL C180
CALL C190
CALL C1B0
CALL C1B0
CALL put
CALL C100
CALL C180
CALL C190
CALL C1B0
end:
JR end
put:
PUSH BC
PUSH DE
LD HL,0400
LD DE,C100
LD B,C0
again:
LD A,(HL+)
LD (DE),A
INC DE
DEC B
JR NZ,again
POP DE
POP BC
RET
@0:0400                    ; at C100
LD HL,C10C
LD (HL),14                 ; INC E becomes INC D
LD L,0E
INC (HL)                   ; the operand of LD C
LD A,C9
NOP
NOP
INC E
LD C,10
LD (C100),A                ; the next one who comes here returns at once
INC B
RET
@0:0480                    ; at C180
LD SP,C18C
LD BC,043C
PUSH BC                    ; INC A and INC B into the last two NOP
NOP
NOP
NOP
NOP
NOP
LD SP,DFFC
RET
@0:0490                    ; at C190
LD (C196),SP
NOP
NOP
LD HL,0000
LD A,L
LDH (A0),A
LD A,H
LDH (A1),A
RET
@0:04B0                    ; at C1B0
LD HL,E1B8
LD (HL),0C                 ; DEC C becomes INC C
NOP
NOP
NOP
DEC C
RET
)", 0xDF00, 0x053D, 0x0300, 0xE1B8, 2053, 4208},

// The routine that starts a transfer to object memory, in three shapes, one of them at two addresses, with the page and the count written after the copy. The tool knows it by itself.
{"transfer", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD HL,plain
LD DE,FF80
CALL copy
LD HL,plain
LD DE,C200
CALL copy
LD HL,short
LD DE,FF90
CALL copy
LD HL,polite
LD DE,FFA0
CALL copy
CALL FF80
LDH A,(46)
LD D,A
LD A,C3
LDH (81),A
LD A,05
LDH (85),A
CALL FF80
LDH A,(46)
LD E,A
CALL C200
LD C,46
LD B,28
LD A,D0
CALL FF90
LD A,77
CALL FFA0
end:
JR end
copy:
LD B,10
more:
LD A,(HL+)
LD (DE),A
INC DE
DEC B
JR NZ,more
RET
plain:
LD A,C1
LDH (46),A
LD A,28
wait:
DEC A
JR NZ,wait
RET
DB 00,00,00,00,00,00
short:
LDH (C),A
count:
DEC B
JR NZ,count
RET
DB 00,00,00,00,00,00,00,00,00,00,00
polite:
DI
PUSH AF
LD A,C2
LDH (46),A
LD A,28
last:
DEC A
JR NZ,last
POP AF
NOP
EI
RET
DB 00,00
)", 0x77C0, 0x0046, 0xC1C3, 0x01D7, 712, 1486},

// Code that lies over D000, where the bank of work memory can change, with a loop over that place; code in cartridge memory that writes beside itself; code up to the last byte of high memory.
{"border", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD BC,0000
LD DE,0003
LD HL,over
CALL place
DW CFF9,000E
LD HL,cartridge
CALL place
DW A000,0008
LD HL,high
CALL place
DW FFF8,0007
CALL CFF9
CALL A000
CALL FFF8
end:
JR end
place:                     ; from HL to the first word behind the CALL, as many bytes as the second one says
LD (C080),SP
PUSH BC
PUSH DE
LD D,H
LD E,L
LD HL,C080
LD A,(HL+)
LD H,(HL)
LD L,A
LD A,(HL+)
LD H,(HL)
LD L,A
LD A,(HL+)
LD C,A
LD A,(HL+)
LD B,A
LD A,(HL+)
INC HL
PUSH HL
LD L,C
LD H,B
LD B,A
byte:
LD A,(DE)
LD (HL+),A
INC DE
DEC B
JR NZ,byte
POP HL
POP DE
POP BC
INC SP
INC SP
JP HL
over:                      ; at CFF9
INC B
INC B
INC B
INC B
INC B
INC B
INC C
LD A,11
INC D
DEC E
JR NZ,F3                   ; to CFF9
RET
cartridge:                 ; at A000
LD A,33
LD (A800),A
INC B
INC D
RET
high:                      ; at FFF8
LD A,(A800)
ADD A,B
LD B,A
SCF
RET
)", 0x4610, 0x4603, 0x0400, 0x0177, 286, 590},

// A program that writes another instruction to one address every time: there is nothing to translate there, and what is behind it is translated.
{"generated", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD BC,0000
LD DE,0000
LD HL,C301
LD (HL),1C                 ; INC E
INC L
LD (HL),C9
CALL round
CALL round
end:
JR end
round:
LD HL,opcodes
next:
LD A,(HL+)
CP A,FF
RET Z
LD (C300),A
CALL C300
JR next
opcodes:
DB 04,05,0C,0D,14,15,3C,3D,37,FF
)", 0xFFC0, 0x0000, 0x0012, 0x0182, 180, 509},

// A place of the ROM that no analysis can know: the page comes out of memory that nobody wrote. It calls another one, and that one code in memory which calls back.
{"places", R"(
@0:0100
JP main
@0:0150
main:
LD SP,DFFE
LD BC,0000
LD DE,0000
LD A,CD
LD (C400),A
LD A,30
LD (C401),A
LD A,42
LD (C402),A
LD A,C9
LD (C403),A
LD A,02
LD (2000),A
LDH A,(F0)
AND A,01
ADD A,42
LD H,A
LD L,10
JP HL
@2:4210
here:
INC B
CALL C400
LD A,B
CP A,05
JR C,here
end:
JR end
@2:4230
INC D
RET
)", 0x05C0, 0x0500, 0x0500, 0x4210, 65, 193},
};

}  // namespace nue::legacy::sm83::test
