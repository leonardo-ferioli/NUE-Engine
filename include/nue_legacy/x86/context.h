// The state of a 32-bit x86 guest thread, as recompiled code sees it. Every generated function is
//
//   void f(X86Context& __restrict ctx, uint8_t* base)
//
// `base` is the host address of guest address 0. Registers live here between functions; the arithmetic flags live in locals of the function that computes them
// (flags.h) and pass through `eflags` only where another function reads them. The offsets are part of the contract: the static_asserts say them.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace nue::legacy::x86 {

class Machine;            // machine.hpp: what the guest asks of the hardware and of whoever runs it
class FunctionTable;      // function_table.hpp: guest address -> host function
struct SetjmpRecords;     // resume.hpp

// The processor's numbering of the registers.
enum X86RegisterNumber : unsigned { X86_EAX, X86_ECX, X86_EDX, X86_EBX, X86_ESP, X86_EBP, X86_ESI, X86_EDI };

// 8 bytes each: compilers join stores to neighbouring 32-bit fields into wider ones, and the narrow load that follows then waits for the store.
union X86Reg {
    uint32_t u32; int32_t s32; uint16_t u16; int16_t s16;
    struct { uint8_t l, h; };           // al, ah
    uint64_t slot;
};

// An x87 register, by its physical number: st(i) is st[(ftop + i) & 7]. `d` is the value. After `fild qword` `i` keeps the 64 bits and the register's bit in `fint`
// says so: titles copy 64-bit integers with fild and fistp, and a double holds 53 bits. An mm register is `mm`; `fmmx` says that the unit was last used as MMX.
struct X87Reg {
    double d;
    union { uint64_t mm; int64_t i; };
};

union alignas(16) X86Xmm { float f[4]; uint32_t u[4]; int32_t i[4]; uint64_t q[2]; uint8_t b[16]; };

// Bits of EFLAGS, and the masks of the flag helpers.
enum : uint32_t {
    X86_CF = 1u << 0, X86_PF = 1u << 2, X86_AF = 1u << 4, X86_ZF = 1u << 6, X86_SF = 1u << 7, X86_IF = 1u << 9, X86_DF = 1u << 10, X86_OF = 1u << 11,
    X86_AC = 1u << 18, X86_ID = 1u << 21,
    X86_ARITHMETIC = X86_CF | X86_PF | X86_AF | X86_ZF | X86_SF | X86_OF,
};

struct alignas(64) X86Context {
    union {
        X86Reg r[8];                                                // 0x000
        struct { X86Reg eax, ecx, edx, ebx, esp, ebp, esi, edi; };
    };
    uint32_t eflags;              // 0x040  DF, IF, AC and ID are always current; the arithmetic flags only where a function hands them to another
    uint32_t eip;                 // 0x044  not kept per instruction: set at traps and by who enters the guest at an address
    uint32_t fs_base;             // 0x048  the thread block: TEB of a Windows program, KPCR on the Xbox
    uint32_t gs_base;             // 0x04C
    uint32_t mxcsr;               // 0x050
    uint16_t fcw;                 // 0x054
    uint16_t fsw;                 // 0x056  without TOP (bits 11-13 are 0 here)
    uint8_t ftop;                 // 0x058  0 to 7
    uint8_t fempty;               // 0x059  one bit per physical register, 1 = empty
    uint8_t fint;                 // 0x05A  one bit per physical register, 1 = `i` holds the exact integer
    uint8_t fmmx;                 // 0x05B  1: the registers hold mm values
    std::atomic<uint32_t> pending;   // 0x05C  not 0: Machine::safepoint() is wanted. Any thread sets it
    uint16_t seg[6];              // 0x060  es cs ss ds fs gs: selectors, storage only
    uint32_t spare[5];            // 0x06C
    X87Reg st[8];                 // 0x080
    X86Xmm xmm[8];                // 0x100
    const FunctionTable* functions;   // 0x180
    Machine* machine;             // 0x188
    uint8_t* base;                // 0x190
    void* thread;                 // 0x198  of who runs the guest
    SetjmpRecords* setjmps;       // 0x1A0  (setjmp is a macro in some C libraries)
    uint64_t spare2[3];           // 0x1A8
};

static_assert(offsetof(X86Context, eflags) == 0x40 && offsetof(X86Context, fs_base) == 0x48 && offsetof(X86Context, mxcsr) == 0x50 && offsetof(X86Context, fcw) == 0x54);
static_assert(offsetof(X86Context, ftop) == 0x58 && offsetof(X86Context, pending) == 0x5C && offsetof(X86Context, seg) == 0x60 && offsetof(X86Context, st) == 0x80);
static_assert(offsetof(X86Context, xmm) == 0x100 && offsetof(X86Context, functions) == 0x180 && offsetof(X86Context, base) == 0x190 && offsetof(X86Context, setjmps) == 0x1A0);
static_assert(sizeof(X86Context) == 0x1C0 && sizeof(X87Reg) == 16 && sizeof(X86Reg) == 8);

using X86Function = void(X86Context& __restrict ctx, uint8_t* base);

// The state a thread starts with: x87 control word 0x027F (53-bit precision, nearest, exceptions masked), MXCSR 0x1F80, x87 stack empty, interrupts enabled.
void x86_init(X86Context& ctx, uint8_t* base, const FunctionTable& functions, Machine& machine);

}  // namespace nue::legacy::x86
