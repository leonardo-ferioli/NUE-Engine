// What the recompiled code of one guest thread works on. Two structures, because the two kinds of processor have different registers:
//
//   PPCContextCell   PlayStation 3: 64-bit registers, 32 vector registers
//   PPCContext750    GameCube, Wii, Wii U: 32-bit registers, floating-point registers of two halves, GQRs
//
// Their layout never depends on the options of the recompiler, so the consoles' libraries are compiled once, apart from any game. Generated code sees its
// profile's structure as PPCContext (code.h).
//
// The recompiled code asks nothing of a console by name. What leaves the guest goes through the function table (calls) or through the hooks (everything else).
#pragma once
#include "nue_legacy/ppc/function_table.h"
#include "nue_legacy/ppc/types.h"

namespace nue::legacy::ppc {

struct PPCContextCell;
struct PPCContext750;
template <class C> using PPCFunctionOf = void(C& ctx, uint8_t* base);      // a recompiled function, or a host function the guest can call
using PPCFunctionCell = PPCFunctionOf<PPCContextCell>;
using PPCFunction750 = PPCFunctionOf<PPCContext750>;

enum class PPCStop : uint32_t {
    IndirectMiss,           // a call to an address without a function
    UnresolvedBranch,       // a branch the recompiler could not follow
    Unimplemented,          // an instruction it does not translate
    SwitchMiss,             // an index outside a jump table
    BadReturn,              // a function returned to another place than its caller
};

// What the guest asks of the machine around it, besides calls. The bridge of the console fills one table for all threads. A null entry is not allowed: start
// from PPCHooks<C>::defaults(), whose entries stop the program with a message.
template <class C> struct PPCHooks {
    void (*syscall)(C& ctx, uint8_t* base);                                                     // sc. It may change any register
    uint64_t (*timebase)(C& ctx);                                                               // mftb: 64 bits, at the rate of the console
    uint64_t (*load)(C& ctx, uint8_t* base, uint32_t address, uint32_t bytes);                  // an access at or above slow_above (configuration of the
    void (*store)(C& ctx, uint8_t* base, uint32_t address, uint64_t value, uint32_t bytes);     // recompiler). 1, 2, 4 or 8 bytes; the value is native
    uint32_t (*mfspr)(C& ctx, uint32_t spr);                                                    // an SPR that has no field in the context
    void (*mtspr)(C& ctx, uint32_t spr, uint32_t value);
    void (*msr_changed)(C& ctx, uint8_t* base, uint32_t old);                                   // mtmsr, after ctx.msr was set
    void (*rfi)(C& ctx, uint8_t* base);
    void (*poll)(C& ctx, uint8_t* base);                                                        // ctx.downcount reached 0 at a backward branch (poll_loops)
    void (*enter)(C& ctx, uint8_t* base, uint32_t function);                                    // the start of every function, while ctx.attention != 0 (enter_hook)
    // stwcx. / stdcx.: stores `value` if nobody wrote the reserved bytes since the load. The default compares and swaps the bytes that were loaded.
    bool (*store_conditional)(C& ctx, uint8_t* base, uint32_t address, uint64_t value, uint32_t bytes);
    void (*trap)(C& ctx, uint32_t address);                                                     // tw, twi, td, tdi whose condition holds. The default goes on
    void (*pipe_full)(C& ctx, uint8_t* base);                                                   // 750: 32 bytes or more wait in ctx.pipe
    void (*stop)(C& ctx, PPCStop why, uint32_t address, const char* what);                      // must not return
    static const PPCHooks& defaults();
};
template <> const PPCHooks<PPCContextCell>& PPCHooks<PPCContextCell>::defaults();
template <> const PPCHooks<PPCContext750>& PPCHooks<PPCContext750>::defaults();

// Bytes on their way to the graphics chip of GameCube and Wii: stores to the write-gather pipe that the recompiler recognised, in memory order.
struct PPCPipe { uint32_t count = 0; uint8_t bytes[60] = {}; };

// Fields both structures have, at the same place, right after the general registers.
#define NUE_PPC_COMMON_FIELDS(Self)                                                                                            \
    uint64_t lr;                                                                                                               \
    PPCRegister ctr;                                                                                                           \
    PPCXERRegister xer;                                                                                                        \
    uint32_t target;                    /* the address an indirect call goes to; where a flat function starts */               \
    PPCCRRegister cr0, cr1, cr2, cr3, cr4, cr5, cr6, cr7;                                                                      \
    PPCRegister reserved;               /* what lwarx or ldarx read */                                                         \
    uint32_t reserved_address;                                                                                                 \
    uint32_t reserved_bytes;            /* 0: no reservation */                                                                \
    const PPCFunctionTable* functions;                                                                                         \
    const PPCHooks<Self>* hooks;                                                                                               \
    void* host;                         /* the bridge's own data of this thread */                                             \
    int32_t downcount;                  /* backward branches until hooks->poll */                                              \
    uint32_t attention;                 /* not 0: hooks->enter wants to see the next function. Other threads set it, atomically */                             \
    PPCFPSCRRegister fpscr;                                                                                                    \
    uint32_t msr;                                                                                                              \
    uint32_t pc;                        /* free for the bridge */

// Named and numbered: ctx.r3 and ctx.r[3] are the same register.
#define NUE_PPC_REGISTERS(Type, p)                                                                                             \
    union {                                                                                                                    \
        struct { Type p##0, p##1, p##2, p##3, p##4, p##5, p##6, p##7, p##8, p##9, p##10, p##11, p##12, p##13, p##14, p##15,    \
                      p##16, p##17, p##18, p##19, p##20, p##21, p##22, p##23, p##24, p##25, p##26, p##27, p##28, p##29, p##30, p##31; }; \
        Type p[32];                                                                                                            \
    };

struct alignas(64) PPCContextCell {
    NUE_PPC_REGISTERS(PPCRegister, r)
    NUE_PPC_COMMON_FIELDS(PPCContextCell)
    uint32_t vrsave;
    uint32_t vscr;                      // NJ 0x10000, SAT 1
    NUE_PPC_REGISTERS(PPCRegister, f)
    NUE_PPC_REGISTERS(PPCVRegister, v)
};

struct alignas(64) PPCContext750 {
    NUE_PPC_REGISTERS(PPCRegister, r)
    NUE_PPC_COMMON_FIELDS(PPCContext750)
    uint32_t gqr[8];                    // bits 0-2 store type, 8-13 store scale, 16-18 load type, 24-29 load scale
    uint32_t hid2;                      // PSE 0x20000000, LSQE 0x80000000, WPE 0x40000000, LCE 0x10000000
    uint32_t srr0, srr1, sprg[4];
    PPCPipe* pipe;
    NUE_PPC_REGISTERS(PPCFRegister, f)
};
#undef NUE_PPC_REGISTERS
#undef NUE_PPC_COMMON_FIELDS

static_assert(offsetof(PPCContextCell, lr) == 256 && offsetof(PPCContext750, lr) == 256 && offsetof(PPCContextCell, pc) == offsetof(PPCContext750, pc));

// Calls a guest address with the registers as they are.
template <class C> inline void ppc_call(C& ctx, uint8_t* base, uint32_t address) {
    ctx.target = address;
    reinterpret_cast<PPCFunctionOf<C>*>(ctx.functions->find(address))(ctx, base);
}
template <class C> inline PPCAnyFunction ppc_any(PPCFunctionOf<C>* function) { return reinterpret_cast<PPCAnyFunction>(function); }

// The `miss` function of a table: hooks->stop with the address.
void ppc_miss_cell(PPCContextCell& ctx, uint8_t* base);
void ppc_miss_750(PPCContext750& ctx, uint8_t* base);
inline PPCAnyFunction ppc_miss(const PPCContextCell*) { return ppc_any<PPCContextCell>(&ppc_miss_cell); }
inline PPCAnyFunction ppc_miss(const PPCContext750*) { return ppc_any<PPCContext750>(&ppc_miss_750); }

// A context as a new thread finds it: everything zero, the default hooks, the host's present rounding mode.
template <class C> inline void ppc_clear(C& ctx, const PPCFunctionTable& functions, const PPCHooks<C>& hooks = PPCHooks<C>::defaults()) {
    std::memset(static_cast<void*>(&ctx), 0, sizeof ctx);
    ctx.functions = &functions;
    ctx.hooks = &hooks;
    ctx.fpscr.loadFromHost();
    ctx.downcount = 1024;
}

}  // namespace nue::legacy::ppc
