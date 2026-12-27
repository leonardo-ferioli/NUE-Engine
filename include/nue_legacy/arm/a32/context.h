// The 32-bit ARM processor as recompiled code sees it: ARM7TDMI (Game Boy Advance, Nintendo DS), ARM946E-S (Nintendo DS), ARM11 (Nintendo 3DS).
//
// A guest function is `void f(A32Context& c, uint8_t* base)`; `base` is the arena in the flat memory model and null in the paged one (memory.h). Four rules, which
// everything else relies on:
//   1. Between functions the context is complete. Registers and flags may live in locals inside a function; they are written back before every call, every hook and
//      every way out.
//   2. A function leaves with c.r[15] = the key of where the guest goes next, whatever the reason: a return, a jump, a system call that did not come back. A key is
//      the address with the state in bit 0 (1: Thumb).
//   3. A host frame holds nothing of the guest that is needed after the frame is dropped: a function may return to the host at any call, hook or loop.
//   4. After a call the caller compares c.r[15] with the return address (code.h: A32_CALL). When they differ, the guest went elsewhere (longjmp, a frame popped by
//      its callee, a thread that the game's own code switched) and a32_resume (run.hpp) finds out where to go on.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::arm {

struct A32Context;
using A32Function = void (*)(A32Context& c, uint8_t* base);

// The status register's low byte without T.
enum : uint32_t {
    kModeUser = 0x10, kModeFiq = 0x11, kModeIrq = 0x12, kModeSupervisor = 0x13, kModeAbort = 0x17, kModeUndefined = 0x1B, kModeSystem = 0x1F, kModeBits = 0x1F,
    kFiqOff = 0x40, kIrqOff = 0x80,
};
enum : uint32_t { kBankUser, kBankFiq, kBankIrq, kBankSupervisor, kBankAbort, kBankUndefined, kBanks };          // of r13, r14 and the saved status register

enum class A32Stop : uint32_t { NoFunction, Unimplemented, Undefined, SwitchMiss, BadAlignment };

// What a console answers. The table stays where it is while its contexts run. a32_default_host() (run.hpp) has every entry filled: `find` over the A32Code of the
// context, no memory outside the fast pages, and a stop with a sentence for the rest.
struct A32Host {
    // The function of a key, null when there is none. The answer is kept in the context's cache until a32_forget().
    A32Function (*find)(A32Context& c, uint32_t key);
    // `svc`. c.r[15] is the key of the instruction after it; a call that goes elsewhere (exit, soft reset) changes it. `number`: the whole comment field.
    void (*svc)(A32Context& c, uint8_t* base, uint32_t number);
    // c.budget is spent. c.r[15] is the key of the place, which is an entry when the tool was told so. It refills the budget, lets time pass, delivers an interrupt
    // (a32_run of the guest's handler), or switches to another fiber. A c.r[15] other than the one it got takes the guest there.
    void (*poll)(A32Context& c, uint8_t* base);
    // Memory that the fast pages do not cover: hardware registers, holes, pages that are watched. `bytes` is 1, 2 or 4 and the address is a multiple of it.
    uint32_t (*read)(A32Context& c, uint32_t address, uint32_t bytes);
    void (*write)(A32Context& c, uint32_t address, uint32_t value, uint32_t bytes);
    uint32_t (*coprocessor_read)(A32Context& c, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2);
    void (*coprocessor_write)(A32Context& c, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t value);
    // The mode or the interrupt masks changed (msr, cps, an exception return): an interrupt that waited may be due. It only makes a note or sets c.budget = 0.
    void (*status_changed)(A32Context& c);
    // After `movs pc, lr`, `ldm {.., pc}^` or `rfe`: the status register and c.r[15] are those of the place the guest returns to. Null: it simply goes there. The
    // Nintendo DS finds here that the game switched threads.
    void (*exception_return)(A32Context& c, uint8_t* base);
    // No function has this key: run it another way (nue_legacy_arm_interp) and leave with c.r[15] where the guest went, or stop.
    void (*miss)(A32Context& c, uint8_t* base, uint32_t key);
    // `what`: the instruction word, or the index. Does not return.
    void (*stop)(A32Context& c, A32Stop why, uint32_t address, uint32_t what);

    // ---- from here on null when a console has nothing to say
    // The guest went to c.r[15] with a stack pointer that no call has which waits on this host stack: a thread or a coroutine that the game's own code switched, or
    // longjmp. A console that keeps a fiber for each thread of the guest looks for the one that this stack pointer belongs to (a32_awaits, run.hpp), changes calls and
    // fibers (a32_change_calls), and returns true when this stack runs again: c.r[15] and c.r[13] then say where it goes on. False: the guest goes on on this host stack.
    bool (*other_stack)(A32Context& c, uint8_t* base);
    // What the title's file or its port calls the code at an address, "OS_Sleep + 0x10", for the texts of stops. False: it has no name.
    bool (*name)(A32Context& c, uint32_t address, char* text, uint32_t bytes);
};

struct A32CacheLine { uint32_t key; uint32_t landing; A32Function function; };         // landing: 1 for a row in the middle of a function, 2 when nobody has asked yet
inline constexpr uint32_t kA32CacheLines = 1024;        // direct mapped by a32_cache_line()
constexpr uint32_t a32_cache_line(uint32_t key) { return (key ^ key >> 10) & (kA32CacheLines - 1); }

// A call that waits for its callee: the key it expects the guest back at, and the stack pointer it had (which of two activations of a recursive function it is).
struct A32Frame { uint32_t key, sp; };

struct alignas(16) A32Context {
    uint32_t r[16];                     // 0x000  r[15]: rule 2. Inside a function pc is a constant
    uint32_t n, z, c, v;                // 0x040  each 0 or 1
    uint32_t q;                         // 0x050  sticky saturation (v5te)
    uint32_t ge;                        // 0x054  4 bits (v6k)
    uint32_t mode;                      // 0x058  mode and interrupt masks: never written without a32_set_status
    int32_t budget;                     // 0x05C  cycles, or loops, until `poll`
    uint8_t* const* read_pages;         // 0x060  pages of 16 KiB over the first 256 MiB: where the page is, or null for host->read
    uint8_t* const* write_pages;        // 0x068
    const A32Host* host;                // 0x070
    A32CacheLine* cache;                // 0x078  kA32CacheLines of them
    A32Frame* frames;                   // 0x080  the calls that wait, the innermost last
    uint32_t depth, depth_limit;        // 0x088
    uint32_t leaving;                   // 0x090  not 0: every function returns to a32_run, which goes on at c.r[15] (1) or ends (2). run.hpp
    uint32_t tls;                       // 0x094  what `mrc p15, 0, rX, c13, c0, 3` reads (v6k)
    uint32_t fpscr;                     // 0x098  as the guest wrote it, compare flags included
    uint32_t processor;                 // 0x09C  Program::processor
    uint32_t exclusive_address, exclusive_bytes;        // 0x0A0  ldrex; 0 bytes: none
    uint64_t exclusive_value;           // 0x0A8
    union {                             // 0x0B0  VFPv2: d[n] is s[2n] (low word) and s[2n + 1]
        float s[32];
        double d[16];
        uint32_t sw[32];
        uint64_t dw[16];
    };
    uint32_t bank_r13_r14[kBanks][2];   // 0x130  of the modes that are not running
    uint32_t bank_spsr[kBanks];         // 0x160  [kBankUser] is not used
    uint32_t fiq_r8_r12[5];             // 0x178  the other side of FIQ
    uint32_t run;                       // 0x18C  the frame of the innermost a32_run
    void* code;                         // 0x190  the A32Code that `find` looks in (module.hpp)
    void* user;                         // 0x198  the bridge's
    // What run.cpp remembers about `frames`. It belongs to a host stack, as they and `depth`, `depth_limit` and `run` do: a32_change_calls() exchanges all of it.
    uint32_t wall;                      // 0x1A0  the frames below this one belong to code that an exception interrupted
    uint32_t depth_end;                 // 0x1A4  the room in `frames`: what the host starts may go above depth_limit. 0: no more than that
    struct { uint32_t key, sp, at, level; } sought;     // 0x1A8  the call `at` is the next one that has to look where the guest is, and those above it need not
    uint32_t reserved[2];               // 0x1B8
};
static_assert(offsetof(A32Context, read_pages) == 0x60 && offsetof(A32Context, s) == 0xB0 && offsetof(A32Context, code) == 0x190 && sizeof(A32Context) == 0x1C0);

inline constexpr uint32_t kA32PageShift = 14, kA32PageBytes = 1u << kA32PageShift, kA32PagedBytes = 0x10000000, kA32Pages = kA32PagedBytes >> kA32PageShift;

}  // namespace nue::legacy::arm
