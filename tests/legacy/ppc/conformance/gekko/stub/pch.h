// What pureikyubu's interpreter (tests/legacy/ppc/third_party/pureikyubu) asks of the emulator it was written for: a processor's registers, memory, and names. In the
// emulator this header brings in all of it; here it is a processor without caches, address translation, interrupts or devices. reference.cpp has the memory.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <math.h>
#include <string.h>

#define GEKKO_INLINE inline
#define _BYTESWAP_UINT16 __builtin_bswap16
#define _BYTESWAP_UINT32 __builtin_bswap32

#define MSR_EE 0x00008000u
#define MSR_PR 0x00004000u
#define MSR_FP 0x00002000u
#define MSR_IR 0x00000020u
#define MSR_DR 0x00000010u
#define HID0_ICE 0x00008000u
#define HID0_DCE 0x00004000u
#define HID0_DLOCK 0x00001000u
#define HID0_ICFI 0x00000800u
#define HID0_DCFI 0x00000400u
#define HID0_NOOPTI 0x00000001u
#define HID2_LSQE 0x80000000u
#define HID2_PSE 0x20000000u
#define HID2_LCE 0x10000000u
#define GEKKO_CR0_LT 0x80000000u
#define GEKKO_CR0_GT 0x40000000u
#define GEKKO_CR0_EQ 0x20000000u
#define GEKKO_CR0_SO 0x10000000u
#define GEKKO_XER_SO 0x80000000u
#define GEKKO_XER_OV 0x40000000u
#define GEKKO_XER_CA 0x20000000u
#define GEKKO_DMAU_MEM_ADDR 0xFFFFFFE0u
#define GEKKO_DMAU_DMA_LEN_U 0x1Fu
#define GEKKO_DMAL_LC_ADDR 0xFFFFFFE0u
#define GEKKO_DMAL_DMA_LD 0x10u
#define GEKKO_DMAL_DMA_LEN_L 3u
#define GEKKO_DMAL_DMA_T 2u
#define GEKKO_DMAL_DMA_F 1u
#define GEKKO_DMA_LEN_SHIFT 2

enum class GEKKO_QUANT_TYPE { SINGLE_FLOAT = 0, U8 = 4, U16 = 5, S8 = 6, S16 = 7 };

namespace GekkoCoreUnitTest { class GekkoCoreUnitTest; }

namespace Debug {
enum class Channel { CPU };
inline void Report(Channel, const char*, ...) {}
void Halt(const char* format, ...);                                     // the interpreter does not know the instruction
namespace GuestProf {
enum class Unit { GekkoInterp };
struct Scope { explicit Scope(Unit) {} };
inline void NoteBlock(uint32_t, int) {}
}  // namespace GuestProf
}  // namespace Debug

namespace Gekko {

enum class Exception : uint32_t {
    EXCEPTION_DSI = 0x300, EXCEPTION_ISI = 0x400, EXCEPTION_EXTERNAL_INTERRUPT = 0x500, EXCEPTION_PROGRAM = 0x700, EXCEPTION_FP_UNAVAILABLE = 0x800,
    EXCEPTION_DECREMENTER = 0x900, EXCEPTION_SYSTEM_CALL = 0xC00,
};
enum class PrivilegedCause { None, FpuEnabled, IllegalInstruction, Privileged, Trap };
enum class MmuAccess { Read, Write, Execute };
enum class MmuResult { Ok, DirectStore };
constexpr uint32_t BadAddress = 0xFFFFFFFFu;

enum SPR {
    XER = 1, LR = 8, CTR = 9, DAR = 19, DEC = 22, SDR1 = 25, SRR0 = 26, SRR1 = 27, SPRG0 = 272, TBL = 284, TBU = 285,
    IBAT0U = 528, IBAT0L, IBAT1U, IBAT1L, IBAT2U, IBAT2L, IBAT3U, IBAT3L, DBAT0U, DBAT0L, DBAT1U, DBAT1L, DBAT2U, DBAT2L, DBAT3U, DBAT3L,
    GQRs = 912, GQR0 = 912, GQR1, GQR2, GQR3, GQR4, GQR5, GQR6, GQR7, HID2, WPAR, DMAU, DMAL, HID0 = 1008, HID1 = 1009, L2CR = 1017,
};
enum class TBR { TBL = 268, TBU = 269 };

class GekkoCore;
class Jit {
public:
    void InvalidateAll() {}
};
struct CpuStats { uint64_t invRfi = 0, invMtmsr = 0, invMtspr = 0, invIcbi = 0, invTlb = 0; };
extern CpuStats stats;

struct TLB {
    void InvalidateAll() {}
    void Invalidate(uint32_t) {}
};
struct GatherBuffer {
    bool NotEmpty() { return false; }
    void Reset() {}
};
// Memory is always up to date, so only what clears a block does something.
struct Cache {
    GekkoCore* core = nullptr;
    void Enable(bool) {}
    void Freeze(bool) {}
    void LockedEnable(bool) {}
    bool IsLockedEnable() { return true; }
    void Flush(uint32_t) {}
    void Invalidate(uint32_t) {}
    void FlashInvalidate() {}
    void Store(uint32_t) {}
    void Touch(uint32_t) {}
    void TouchForStore(uint32_t) {}
    void Zero(uint32_t address);
    void ZeroLocked(uint32_t address) { Zero(address); }
    void LockedCacheDma(bool, uint32_t, uint32_t, size_t) {}
};

}  // namespace Gekko

#include "gekkodec.h"

union FPREG { double dbl; uint64_t uval; };
union TBREG {
    int64_t sval;
    uint64_t uval;
    struct { uint32_t l, u; } Part;
};
struct GekkoRegs {
    uint32_t gpr[32];
    FPREG fpr[32], ps1[32];
    uint32_t spr[1024], sr[16];
    uint32_t cr, msr, fpscr, pc;
    TBREG tb;
};

namespace Gekko {

class GekkoCore {
public:
    GekkoRegs regs = {};
    uint8_t* memory = nullptr;                                          // guest address 0
    bool outside = false;                                               // something was read or written that is not there
    bool halted = false;                                                // Halt() was called
    Gekko::Exception raised = {};

    bool exception = false, decreq = false, intFlag = false, resetInstructionCounter = false, opcodeStatsEnabled = false, trace_locked_dma_regs = false;
    bool RESERVE = false;
    uint32_t RESERVE_ADDR = 0;
    PrivilegedCause PrCause = PrivilegedCause::None;
    MmuResult MmuLastResult = MmuResult::Ok;
    size_t ops = 0;
    int opcodeStats[size_t(Instruction::Max)] = {};
    TLB itlb, dtlb;
    Cache own_cache;
    Cache *cache = &own_cache, *icache = &own_cache;
    GatherBuffer own_gather;
    GatherBuffer* gatherBuffer = &own_gather;
    Jit* jit = nullptr;

    GekkoCore() { own_cache.core = this; }
    void Tick() {}
    void Exception(Gekko::Exception code) { exception = true; raised = code; }
    void UpdateHtabRange() {}
    uint32_t EffectiveToPhysical(uint32_t address, MmuAccess, int& WIMG) { WIMG = 0; return address == BadAddress ? address - 1 : address; }        // there is no bad one
    void Fetch(uint32_t address, uint32_t* word) { ReadWord(address, word); }

    void ReadByte(uint32_t address, uint32_t* to) { *to = uint32_t(Read(address, 1)); }
    void ReadHalf(uint32_t address, uint32_t* to) { *to = uint32_t(Read(address, 2)); }
    void ReadWord(uint32_t address, uint32_t* to) { *to = uint32_t(Read(address, 4)); }
    void ReadDouble(uint32_t address, uint64_t* to) { *to = Read(address, 8); }
    void WriteByte(uint32_t address, uint32_t value) { Write(address, value, 1); }
    void WriteHalf(uint32_t address, uint32_t value) { Write(address, value, 2); }
    void WriteWord(uint32_t address, uint32_t value) { Write(address, value, 4); }
    void WriteDouble(uint32_t address, uint64_t* value) { Write(address, *value, 8); }
    uint64_t Read(uint32_t address, uint32_t bytes);
    void Write(uint32_t address, uint64_t value, uint32_t bytes);
};

}  // namespace Gekko

#include "gekkoc.h"

extern Gekko::GekkoCore* Core;
