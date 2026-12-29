// Numbers of the processor, and of the places that the operating system inside every game keeps in low memory.
#pragma once
#include <cstdint>

namespace nue::legacy::dol::bridge {

// ---- MSR
inline constexpr uint32_t kEe = 0x8000;                         // interrupts and the decrementer are taken
inline constexpr uint32_t kTranslation = 0x0030;                // IR, DR: the SDK turns both on before it calls a handler
inline constexpr uint32_t kClearedByException = 0x0004EF36;     // POW, EE, PR, FP, FE0, SE, BE, FE1, IR, DR, PM, RI
inline constexpr uint32_t kBroughtByRfi = 0x87C0FFFF;           // the bits of SRR1 that rfi puts into MSR; it clears POW
inline constexpr uint32_t kPow = 0x00040000;
inline constexpr uint32_t kMsrAtStart = 0x2032;                 // FP, IR, DR, RI: as a disc's program is entered

// ---- special purpose registers that reach the hooks
enum Spr : uint32_t {
    kDsisr = 18, kDar = 19, kDec = 22, kSdr1 = 25, kEar = 282, kTblWrite = 284, kTbuWrite = 285, kPvr = 287,
    kIbat0u = 528, kDbat3l = 543, kIbat4u = 560, kDbat7l = 575,
    kWpar = 921, kDmau = 922, kDmal = 923, kEcid0 = 924, kEcid2 = 926,
    kUmmcr0 = 936, kUpmc4 = 942, kMmcr0 = 952, kPmc4 = 958,     // what a user program reads at 936 and up is what the system has at 952 and up
    kHid0 = 1008, kHid1 = 1009, kIabr = 1010, kHid4 = 1011, kDabr = 1013, kL2cr = 1017, kIctc = 1019, kThrm1 = 1020, kThrm2 = 1021, kThrm3 = 1022,
};
inline constexpr uint32_t kHid0Flashes = 0x00000C00;            // ICFI, DCFI: done at once, so they never stay set

// ---- addresses of the program
inline constexpr uint32_t kMemory1 = 0x80000000, kMemory2 = 0x90000000, kLockedCache = 0xE0000000, kLockedCacheBytes = 16384;
inline constexpr uint32_t kPipePage = 0xCC008000;
inline constexpr uint32_t kUserMask = 0x800000C4, kSystemMask = 0x800000C8;      // interrupts by number, highest bit first; a set bit is one that waits
inline constexpr uint32_t kCurrentContext = 0x800000D4;                         // OSContext*, a pointer of the program
inline constexpr uint32_t kExceptionHandlers = 0x80003000, kInterruptHandlers = 0x80003040;
inline constexpr uint32_t kDecrementerException = 8;

// ---- OSContext, as far as the exception vectors fill it
inline constexpr uint32_t kContextCr = 0x80, kContextLr = 0x84, kContextCtr = 0x88, kContextXer = 0x8C, kContextSrr0 = 0x198, kContextSrr1 = 0x19C;
inline constexpr uint32_t kContextState = 0x1A2 /* 16 bits */, kContextGqr = 0x1A4, kContextBytes = 0x2C8;
inline constexpr uint16_t kStateException = 2;                  // saved by an exception: the scheduler does not save this thread again

}  // namespace nue::legacy::dol::bridge
