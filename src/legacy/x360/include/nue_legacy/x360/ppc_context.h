#ifndef PPC_CONTEXT_H_INCLUDED
#define PPC_CONTEXT_H_INCLUDED

#ifndef PPC_CONFIG_H_INCLUDED
#error "ppc_config.h must be included before ppc_context.h"
#endif

#include <atomic>
#include <climits>
#include <cmath>
#include <csetjmp>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <x86/avx.h>
#include <x86/sse.h>
#include <x86/sse4.1.h>
#include <x86/fma.h>

// SSE3 constants are missing from simde
#ifndef _MM_DENORMALS_ZERO_MASK
#define _MM_DENORMALS_ZERO_MASK 0x0040
#endif

#define PPC_JOIN(x, y) x##y
#define PPC_XSTRINGIFY(x) #x
#define PPC_STRINGIFY(x) PPC_XSTRINGIFY(x)
#define PPC_FUNC(x) void x(PPCContext& __restrict ctx, uint8_t* base)
#define PPC_FUNC_IMPL(x) extern "C" PPC_FUNC(x)
#define PPC_EXTERN_FUNC(x) extern PPC_FUNC(x)
#define PPC_WEAK_FUNC(x) __attribute__((weak,noinline)) PPC_FUNC(x)

#define PPC_FUNC_PROLOGUE() __builtin_assume(((size_t)base & 0x1F) == 0)

// Guest memory accesses. Relaxed atomics by default: each access is emitted once, at its width and in program
// order (never merged, split, removed or hoisted out of a spin loop), like volatile, but unlike volatile they
// don't make the compiler reload every ctx register after each access. (clang-cl compiles volatile with MSVC
// acquire/release semantics, which blocks all motion of other memory accesses around it.) Guest ordering comes
// from lwsync/sync/eieio as on the console. Define PPC_VOLATILE_GUEST_ACCESS for XenonRecomp's volatile accesses.
#ifndef PPC_GUEST_LOAD
#ifdef PPC_VOLATILE_GUEST_ACCESS
#define PPC_GUEST_LOAD(T, p) (*(volatile T*)(p))
#define PPC_GUEST_STORE(T, p, v) (*(volatile T*)(p) = (v))
#else
#define PPC_GUEST_LOAD(T, p) __atomic_load_n((T*)(p), __ATOMIC_RELAXED)
#define PPC_GUEST_STORE(T, p, v) __atomic_store_n((T*)(p), (T)(v), __ATOMIC_RELAXED)
#endif
#endif

// Guest vector accesses (lvx, lvlx, lvrx, stvx). Volatile, so the compiler can't merge, remove or reuse them across
// the relaxed scalar accesses (a vector load re-read after a flag spin loop must be read again). A 16-byte volatile
// is a plain volatile under clang-cl, not acquire/release.
#ifndef PPC_GUEST_VLOAD
#ifdef PPC_VOLATILE_GUEST_ACCESS
#define PPC_GUEST_VLOAD(p) simde_mm_load_si128((simde__m128i*)(p))
#define PPC_GUEST_VSTORE(p, v) simde_mm_store_si128((simde__m128i*)(p), (v))
#else
#define PPC_GUEST_VLOAD(p) (*(volatile simde__m128i*)(p))
#define PPC_GUEST_VSTORE(p, v) (*(volatile simde__m128i*)(p) = (v))
#endif
#endif

#ifndef PPC_LOAD_U8
#define PPC_LOAD_U8(x) PPC_GUEST_LOAD(uint8_t, base + (x))
#endif

#ifndef PPC_LOAD_U16
#define PPC_LOAD_U16(x) __builtin_bswap16(PPC_GUEST_LOAD(uint16_t, base + (x)))
#endif

#ifndef PPC_LOAD_U32
#define PPC_LOAD_U32(x) __builtin_bswap32(PPC_GUEST_LOAD(uint32_t, base + (x)))
#endif

#ifndef PPC_LOAD_U64
#define PPC_LOAD_U64(x) __builtin_bswap64(PPC_GUEST_LOAD(uint64_t, base + (x)))
#endif

// Accesses at a constant offset from r1 under volatile_as_local: the function's own frame, which no
// other thread changes while it isn't calling anything, so the compiler may merge and drop them.
#ifndef PPC_STACK_LOAD_U8
#define PPC_STACK_LOAD_U8(x) (*(uint8_t*)(base + (x)))
#define PPC_STACK_LOAD_U16(x) __builtin_bswap16(*(uint16_t*)(base + (x)))
#define PPC_STACK_LOAD_U32(x) __builtin_bswap32(*(uint32_t*)(base + (x)))
#define PPC_STACK_LOAD_U64(x) __builtin_bswap64(*(uint64_t*)(base + (x)))
#define PPC_STACK_STORE_U8(x, y) (void)(*(uint8_t*)(base + (x)) = uint8_t(y))
#define PPC_STACK_STORE_U16(x, y) (void)(*(uint16_t*)(base + (x)) = __builtin_bswap16(y))
#define PPC_STACK_STORE_U32(x, y) (void)(*(uint32_t*)(base + (x)) = __builtin_bswap32(y))
#define PPC_STACK_STORE_U64(x, y) (void)(*(uint64_t*)(base + (x)) = __builtin_bswap64(y))
#define PPC_STACK_VLOAD(p) simde_mm_load_si128((const simde__m128i*)(p))
#define PPC_STACK_VSTORE(p, v) simde_mm_store_si128((simde__m128i*)(p), (v))
#endif

// TODO: Implement.
// These are currently unused. However, MMIO loads could possibly be handled statically with some profiling and a fallback.
// The fallback would be a runtime exception handler which will intercept reads from MMIO regions 
// and log the PC for compiling to static code later.
#ifndef PPC_MM_LOAD_U8
#define PPC_MM_LOAD_U8(x)  PPC_LOAD_U8 (x)
#endif

#ifndef PPC_MM_LOAD_U16
#define PPC_MM_LOAD_U16(x) PPC_LOAD_U16(x)
#endif

#ifndef PPC_MM_LOAD_U32
#define PPC_MM_LOAD_U32(x) PPC_LOAD_U32(x)
#endif

#ifndef PPC_MM_LOAD_U64
#define PPC_MM_LOAD_U64(x) PPC_LOAD_U64(x)
#endif

#ifndef PPC_STORE_U8
#define PPC_STORE_U8(x, y) PPC_GUEST_STORE(uint8_t, base + (x), uint8_t(y))
#endif

#ifndef PPC_STORE_U16
#define PPC_STORE_U16(x, y) PPC_GUEST_STORE(uint16_t, base + (x), __builtin_bswap16(y))
#endif

#ifndef PPC_STORE_U32
#define PPC_STORE_U32(x, y) PPC_GUEST_STORE(uint32_t, base + (x), __builtin_bswap32(y))
#endif

#ifndef PPC_STORE_U64
#define PPC_STORE_U64(x, y) PPC_GUEST_STORE(uint64_t, base + (x), __builtin_bswap64(y))
#endif

// MMIO Store handling is completely reliant on being preeceded by eieio.
// TODO: Verify if that's always the case.
#ifndef PPC_MM_STORE_U8
#define PPC_MM_STORE_U8(x, y)   PPC_STORE_U8 (x, y)
#endif

#ifndef PPC_MM_STORE_U16
#define PPC_MM_STORE_U16(x, y)  PPC_STORE_U16(x, y)
#endif

#ifndef PPC_MM_STORE_U32
#define PPC_MM_STORE_U32(x, y)  PPC_STORE_U32(x, y)
#endif

#ifndef PPC_MM_STORE_U64
#define PPC_MM_STORE_U64(x, y)  PPC_STORE_U64(x, y)
#endif

#ifndef PPC_CALL_FUNC
#define PPC_CALL_FUNC(x) x(ctx, base)
#endif

#define PPC_MEMORY_SIZE 0x100000000ull

// The indirect-call table: one host pointer per 4-byte guest code word. Its guest address is
// PPC_FUNC_TABLE_BASE (function_table_address in the config), right after the image by default.
#ifndef PPC_FUNC_TABLE_BASE
#define PPC_FUNC_TABLE_BASE (PPC_IMAGE_BASE + PPC_IMAGE_SIZE)
#endif

#define PPC_LOOKUP_FUNC(x, y) *(PPCFunc**)(x + PPC_FUNC_TABLE_BASE + (uint64_t(uint32_t(y) - PPC_CODE_BASE) * 2))

// The guest's timebase (mftb). The console's runs at 49.875 MHz from boot; a port that needs real
// time from it should define this (the raw host counter is the default).
#ifndef PPC_MFTB
#define PPC_MFTB() __rdtsc()
#endif

// Memory barriers. By default they only stop the compiler moving memory accesses across them.
// PPC_CONFIG_HARDWARE_FENCES (hardware_fences = true) makes sync a full fence (mfence on x64: the one
// ordering x64 doesn't give for free is a store before a later load) and lwsync/eieio an acquire-
// release fence (free on x64, dmb on arm64). isync is always a compiler barrier.
#ifdef PPC_CONFIG_HARDWARE_FENCES
#ifndef PPC_SYNC
#define PPC_SYNC() std::atomic_thread_fence(std::memory_order_seq_cst)
#endif
#ifndef PPC_LWSYNC
#define PPC_LWSYNC() std::atomic_thread_fence(std::memory_order_acq_rel)
#endif
#ifndef PPC_EIEIO
#define PPC_EIEIO() std::atomic_thread_fence(std::memory_order_acq_rel)
#endif
#endif
#ifndef PPC_SYNC
#define PPC_SYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
#endif
#ifndef PPC_LWSYNC
#define PPC_LWSYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
#endif
#ifndef PPC_EIEIO
#define PPC_EIEIO() std::atomic_signal_fence(std::memory_order_seq_cst)
#endif
#ifndef PPC_ISYNC
#define PPC_ISYNC() std::atomic_signal_fence(std::memory_order_seq_cst)
#endif

// A guest trap instruction (tw/twi/td/tdi) whose condition held: an assert or debug break in the
// game. Ignored by default, as a retail console without a debugger would crash instead.
#ifndef PPC_TRAP
#define PPC_TRAP(address) ((void)0)
#endif

// Emitted where the recompiler couldn't produce faithful code; both trap by default. A port can
// define them (before this header) to log the guest addresses first. They must not return.
#ifndef PPC_UNRESOLVED_BRANCH
#define PPC_UNRESOLVED_BRANCH(from, to) __builtin_trap()
#endif

#ifndef PPC_UNIMPLEMENTED
#define PPC_UNIMPLEMENTED(address, what) __builtin_trap()
#endif

// A switch index past the end of its table. The guest's bounds check rules it out, so by default
// the compiler may assume it can't happen (the same code as before this macro existed). A port
// can define it to log the bctr's address and the index if a table's size is in doubt; it should
// then trap. (If it returns, the recompiled function returns: it never runs on past the switch.)
#ifndef PPC_SWITCH_MISS
#define PPC_SWITCH_MISS(address, index) __builtin_unreachable()
#endif

// An indirect call through an empty table slot (no recompiled function at that address) calls
// null. Define PPC_CHECK_INDIRECT_CALLS to call PPC_INDIRECT_MISS(address) instead (a branch per
// call; it traps by default, and a port can define it to log the target first). A port can also
// fill the empty slots with a stub at load time, which costs nothing per call.
#ifndef PPC_INDIRECT_MISS
#define PPC_INDIRECT_MISS(address) __builtin_trap()
#endif

#ifndef PPC_CALL_INDIRECT_FUNC
#ifdef PPC_CHECK_INDIRECT_CALLS
// Out-of-range targets (null, a data pointer) are checked before the table is read.
#define PPC_CALL_INDIRECT_FUNC(x) \
    ((uint32_t(x) - uint32_t(PPC_CODE_BASE) < uint32_t(PPC_CODE_SIZE) && (PPC_LOOKUP_FUNC(base, x)) != nullptr) ? \
        (PPC_LOOKUP_FUNC(base, x))(ctx, base) : PPC_INDIRECT_MISS(uint32_t(x)))
#else
#define PPC_CALL_INDIRECT_FUNC(x) (PPC_LOOKUP_FUNC(base, x))(ctx, base)
#endif
#endif

typedef void PPCFunc(struct PPCContext& __restrict__ ctx, uint8_t* base);

struct PPCFuncMapping
{
    size_t guest;
    PPCFunc* host;
};

extern PPCFuncMapping PPCFuncMappings[];

union PPCRegister
{
    int8_t s8;
    uint8_t u8;
    int16_t s16;
    uint16_t u16;
    int32_t s32;
    uint32_t u32;
    int64_t s64;
    uint64_t u64;
    float f32;
    double f64;
};

struct PPCXERRegister
{
    uint8_t so;
    uint8_t ov;
    uint8_t ca;
};

struct PPCCRRegister
{
    uint8_t lt;
    uint8_t gt;
    uint8_t eq;
    union
    {
        uint8_t so;
        uint8_t un;
    };

    template<typename T>
    inline void compare(T left, T right, const PPCXERRegister& xer) noexcept
    {
        lt = left < right;
        gt = left > right;
        eq = left == right;
        so = xer.so;
    }

    inline void compare(double left, double right) noexcept
    {
        un = __builtin_isnan(left) || __builtin_isnan(right);
        lt = !un && (left < right);
        gt = !un && (left > right);
        eq = !un && (left == right);
    }

    inline void setFromMask(simde__m128 mask, int imm) noexcept
    {
        int m = simde_mm_movemask_ps(mask);
        lt = m == imm; // all equal
        gt = 0;
        eq = m == 0; // none equal
        so = 0;
    }

    inline void setFromMask(simde__m128i mask, int imm) noexcept
    {
        int m = simde_mm_movemask_epi8(mask);
        lt = m == imm; // all equal
        gt = 0;
        eq = m == 0; // none equal
        so = 0;
    }
};

union alignas(0x10) PPCVRegister
{
    int8_t s8[16];
    uint8_t u8[16];
    int16_t s16[8];
    uint16_t u16[8];
    int32_t s32[4];
    uint32_t u32[4];
    int64_t s64[2];
    uint64_t u64[2];
    float f32[4];
    double f64[2];
};

#define PPC_ROUND_NEAREST 0x00
#define PPC_ROUND_TOWARD_ZERO 0x01
#define PPC_ROUND_UP 0x02
#define PPC_ROUND_DOWN 0x03
#define PPC_ROUND_MASK 0x03

struct PPCFPSCRRegister
{
    uint32_t csr;

    // simde does not handle denormal flags, so we need to implement per-arch.
#if defined(__x86_64__) || defined(_M_X64)
    static constexpr size_t RoundShift = 13;
    static constexpr size_t RoundMask = SIMDE_MM_ROUND_MASK;
    static constexpr size_t FlushMask = SIMDE_MM_FLUSH_ZERO_MASK | _MM_DENORMALS_ZERO_MASK;
    static constexpr size_t GuestToHost[] = { SIMDE_MM_ROUND_NEAREST, SIMDE_MM_ROUND_TOWARD_ZERO, SIMDE_MM_ROUND_UP, SIMDE_MM_ROUND_DOWN };
    // MXCSR.RC: 1 is down, 2 is up
    static constexpr size_t HostToGuest[] = { PPC_ROUND_NEAREST, PPC_ROUND_DOWN, PPC_ROUND_UP, PPC_ROUND_TOWARD_ZERO };

    inline uint32_t getcsr() noexcept
    {
        return simde_mm_getcsr();
    }

    inline void setcsr(uint32_t csr) noexcept
    {
        simde_mm_setcsr(csr);
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    // RMode
    static constexpr size_t RoundShift = 22;
    static constexpr size_t RoundMask = 3 << RoundShift;
    // FZ and FZ16
    static constexpr size_t FlushMask = (1 << 19) | (1 << 24);
    // Nearest, Zero, +Infinity, -Infinity
    static constexpr size_t GuestToHost[] = { 0 << RoundShift, 3 << RoundShift, 1 << RoundShift, 2 << RoundShift };
    // FPCR.RMode: 1 is up, 2 is down, the opposite of MXCSR
    static constexpr size_t HostToGuest[] = { PPC_ROUND_NEAREST, PPC_ROUND_UP, PPC_ROUND_DOWN, PPC_ROUND_TOWARD_ZERO };

    inline uint32_t getcsr() noexcept
    {
        uint64_t csr;
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(csr));
        return csr;
    }

    inline void setcsr(uint32_t csr) noexcept
    {
        __asm__ __volatile__("msr fpcr, %0" : : "r"(csr));
    }
#else
#   error "Missing implementation for FPSCR."
#endif

    // the two tables must undo each other, or a guest that saves and restores FPSCR ends up in another rounding mode
    static_assert(HostToGuest[GuestToHost[PPC_ROUND_NEAREST] >> RoundShift] == PPC_ROUND_NEAREST);
    static_assert(HostToGuest[GuestToHost[PPC_ROUND_TOWARD_ZERO] >> RoundShift] == PPC_ROUND_TOWARD_ZERO);
    static_assert(HostToGuest[GuestToHost[PPC_ROUND_UP] >> RoundShift] == PPC_ROUND_UP);
    static_assert(HostToGuest[GuestToHost[PPC_ROUND_DOWN] >> RoundShift] == PPC_ROUND_DOWN);

    inline uint32_t loadFromHost() noexcept
    {
        csr = getcsr();
        return HostToGuest[(csr & RoundMask) >> RoundShift];
    }
        
    inline void storeFromGuest(uint32_t value) noexcept
    {
        csr &= ~RoundMask;
        csr |= GuestToHost[value & PPC_ROUND_MASK];
        setcsr(csr);
    }

    inline void enableFlushModeUnconditional() noexcept
    {
        csr |= FlushMask;
        setcsr(csr);
    }

    inline void disableFlushModeUnconditional() noexcept
    {
        csr &= ~FlushMask;
        setcsr(csr);
    }

    inline void enableFlushMode() noexcept
    {
        if ((csr & FlushMask) != FlushMask) [[unlikely]]
        {
            csr |= FlushMask;
            setcsr(csr);
        }
    }

    inline void disableFlushMode() noexcept
    {
        if ((csr & FlushMask) != 0) [[unlikely]]
        {
            csr &= ~FlushMask;
            setcsr(csr);
        }
    }
};

struct alignas(0x40) PPCContext
{
    PPCRegister r3;
#ifndef PPC_CONFIG_NON_ARGUMENT_AS_LOCAL
    PPCRegister r0;
#endif
    PPCRegister r1;
#ifndef PPC_CONFIG_NON_ARGUMENT_AS_LOCAL
    PPCRegister r2;
#endif
    PPCRegister r4;
    PPCRegister r5;
    PPCRegister r6;
    PPCRegister r7;
    PPCRegister r8;
    PPCRegister r9;
    PPCRegister r10;
#ifndef PPC_CONFIG_NON_ARGUMENT_AS_LOCAL
    PPCRegister r11;
    PPCRegister r12;
#endif
    PPCRegister r13;
#if !defined(PPC_CONFIG_NON_VOLATILE_AS_LOCAL) || defined(PPC_CONFIG_NON_VOLATILE_IN_CONTEXT)
    PPCRegister r14;
    PPCRegister r15;
    PPCRegister r16;
    PPCRegister r17;
    PPCRegister r18;
    PPCRegister r19;
    PPCRegister r20;
    PPCRegister r21;
    PPCRegister r22;
    PPCRegister r23;
    PPCRegister r24;
    PPCRegister r25;
    PPCRegister r26;
    PPCRegister r27;
    PPCRegister r28;
    PPCRegister r29;
    PPCRegister r30;
    PPCRegister r31;
#endif

#ifndef PPC_CONFIG_SKIP_LR
    uint64_t lr;
#endif
#ifndef PPC_CONFIG_CTR_AS_LOCAL
    PPCRegister ctr;
#endif
#ifndef PPC_CONFIG_XER_AS_LOCAL
    PPCXERRegister xer;
#endif
#ifndef PPC_CONFIG_RESERVED_AS_LOCAL
    PPCRegister reserved;
#endif
#ifndef PPC_CONFIG_SKIP_MSR
    uint32_t msr = 0x200A000;
#endif
#ifndef PPC_CONFIG_CR_AS_LOCAL
    PPCCRRegister cr0;
    PPCCRRegister cr1;
    PPCCRRegister cr2;
    PPCCRRegister cr3;
    PPCCRRegister cr4;
    PPCCRRegister cr5;
    PPCCRRegister cr6;
    PPCCRRegister cr7;
#endif
    PPCFPSCRRegister fpscr;

#ifndef PPC_CONFIG_NON_ARGUMENT_AS_LOCAL
    PPCRegister f0;
#endif
    PPCRegister f1;
    PPCRegister f2;
    PPCRegister f3;
    PPCRegister f4;
    PPCRegister f5;
    PPCRegister f6;
    PPCRegister f7;
    PPCRegister f8;
    PPCRegister f9;
    PPCRegister f10;
    PPCRegister f11;
    PPCRegister f12;
    PPCRegister f13;
#if !defined(PPC_CONFIG_NON_VOLATILE_AS_LOCAL) || defined(PPC_CONFIG_NON_VOLATILE_IN_CONTEXT)
    PPCRegister f14;
    PPCRegister f15;
    PPCRegister f16;
    PPCRegister f17;
    PPCRegister f18;
    PPCRegister f19;
    PPCRegister f20;
    PPCRegister f21;
    PPCRegister f22;
    PPCRegister f23;
    PPCRegister f24;
    PPCRegister f25;
    PPCRegister f26;
    PPCRegister f27;
    PPCRegister f28;
    PPCRegister f29;
    PPCRegister f30;
    PPCRegister f31;
#endif

    PPCVRegister v0;
    PPCVRegister v1;
    PPCVRegister v2;
    PPCVRegister v3;
    PPCVRegister v4;
    PPCVRegister v5;
    PPCVRegister v6;
    PPCVRegister v7;
    PPCVRegister v8;
    PPCVRegister v9;
    PPCVRegister v10;
    PPCVRegister v11;
    PPCVRegister v12;
    PPCVRegister v13;
#if !defined(PPC_CONFIG_NON_VOLATILE_AS_LOCAL) || defined(PPC_CONFIG_NON_VOLATILE_IN_CONTEXT)
    PPCVRegister v14;
    PPCVRegister v15;
    PPCVRegister v16;
    PPCVRegister v17;
    PPCVRegister v18;
    PPCVRegister v19;
    PPCVRegister v20;
    PPCVRegister v21;
    PPCVRegister v22;
    PPCVRegister v23;
    PPCVRegister v24;
    PPCVRegister v25;
    PPCVRegister v26;
    PPCVRegister v27;
    PPCVRegister v28;
    PPCVRegister v29;
    PPCVRegister v30;
    PPCVRegister v31;
#endif
#ifndef PPC_CONFIG_NON_ARGUMENT_AS_LOCAL
    PPCVRegister v32;
    PPCVRegister v33;
    PPCVRegister v34;
    PPCVRegister v35;
    PPCVRegister v36;
    PPCVRegister v37;
    PPCVRegister v38;
    PPCVRegister v39;
    PPCVRegister v40;
    PPCVRegister v41;
    PPCVRegister v42;
    PPCVRegister v43;
    PPCVRegister v44;
    PPCVRegister v45;
    PPCVRegister v46;
    PPCVRegister v47;
    PPCVRegister v48;
    PPCVRegister v49;
    PPCVRegister v50;
    PPCVRegister v51;
    PPCVRegister v52;
    PPCVRegister v53;
    PPCVRegister v54;
    PPCVRegister v55;
    PPCVRegister v56;
    PPCVRegister v57;
    PPCVRegister v58;
    PPCVRegister v59;
    PPCVRegister v60;
    PPCVRegister v61;
    PPCVRegister v62;
    PPCVRegister v63;
#endif
#if !defined(PPC_CONFIG_NON_VOLATILE_AS_LOCAL) || defined(PPC_CONFIG_NON_VOLATILE_IN_CONTEXT)
    PPCVRegister v64;
    PPCVRegister v65;
    PPCVRegister v66;
    PPCVRegister v67;
    PPCVRegister v68;
    PPCVRegister v69;
    PPCVRegister v70;
    PPCVRegister v71;
    PPCVRegister v72;
    PPCVRegister v73;
    PPCVRegister v74;
    PPCVRegister v75;
    PPCVRegister v76;
    PPCVRegister v77;
    PPCVRegister v78;
    PPCVRegister v79;
    PPCVRegister v80;
    PPCVRegister v81;
    PPCVRegister v82;
    PPCVRegister v83;
    PPCVRegister v84;
    PPCVRegister v85;
    PPCVRegister v86;
    PPCVRegister v87;
    PPCVRegister v88;
    PPCVRegister v89;
    PPCVRegister v90;
    PPCVRegister v91;
    PPCVRegister v92;
    PPCVRegister v93;
    PPCVRegister v94;
    PPCVRegister v95;
    PPCVRegister v96;
    PPCVRegister v97;
    PPCVRegister v98;
    PPCVRegister v99;
    PPCVRegister v100;
    PPCVRegister v101;
    PPCVRegister v102;
    PPCVRegister v103;
    PPCVRegister v104;
    PPCVRegister v105;
    PPCVRegister v106;
    PPCVRegister v107;
    PPCVRegister v108;
    PPCVRegister v109;
    PPCVRegister v110;
    PPCVRegister v111;
    PPCVRegister v112;
    PPCVRegister v113;
    PPCVRegister v114;
    PPCVRegister v115;
    PPCVRegister v116;
    PPCVRegister v117;
    PPCVRegister v118;
    PPCVRegister v119;
    PPCVRegister v120;
    PPCVRegister v121;
    PPCVRegister v122;
    PPCVRegister v123;
    PPCVRegister v124;
    PPCVRegister v125;
    PPCVRegister v126;
    PPCVRegister v127;
#endif
};

inline uint8_t VectorMaskL[] =
{
    0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00,
    0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
    0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02,
    0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03,
    0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D, 0x0C,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E, 0x0D,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0E,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F,
};

// Shifts of four words, each by the lower five bits of its own count. Clang's vectors: one instruction on both kinds of processor.
typedef uint32_t ppc_u32x4 __attribute__((vector_size(16)));
typedef int32_t ppc_s32x4 __attribute__((vector_size(16)));
inline simde__m128i ppc_shift_left(simde__m128i a, simde__m128i n) { return (simde__m128i)((ppc_u32x4)a << ((ppc_u32x4)n & 31u)); }
inline simde__m128i ppc_shift_right(simde__m128i a, simde__m128i n) { return (simde__m128i)((ppc_u32x4)a >> ((ppc_u32x4)n & 31u)); }
inline simde__m128i ppc_shift_right_signed(simde__m128i a, simde__m128i n) { return (simde__m128i)((ppc_s32x4)a >> ((ppc_s32x4)n & 31)); }

// One word of a register that need not be in memory for it.
inline uint32_t ppc_word(simde__m128i v, uint32_t i) { return ((ppc_u32x4)v)[i & 3]; }

// vupkd3d128 of a colour: a, r, g, b in the lowest word to 1 + n / 2^23 each
inline simde__m128i ppc_unpack_color(simde__m128i v)
{
    const simde__m128i order = simde_mm_setr_epi8(3, -1, -1, -1, 0, -1, -1, -1, 1, -1, -1, -1, 2, -1, -1, -1);
    return simde_mm_or_si128(simde_mm_shuffle_epi8(v, order), simde_mm_set1_epi32(0x3F800000));
}

// vmsum3fp128: x, y and z are lanes 3, 2 and 1
inline simde__m128 ppc_dot3(simde__m128 a, simde__m128 b)
{
#ifdef __aarch64__
    return (simde__m128)vdupq_n_f32(vaddvq_f32(vsetq_lane_f32(0.0f, vmulq_f32((float32x4_t)a, (float32x4_t)b), 0)));
#else
    return simde_mm_dp_ps(a, b, 0xEF);
#endif
}

// Unaligned vector accesses. In a register the bytes are in reverse order: byte 15 is the one at the lowest address.
#define PPC_HALF_VLOAD(p) simde_mm_load_si128((const simde__m128i*)(p))

// lvlx at `left` and lvrx at `right`, joined. `a` and `b` are the two halves, for when the addresses are not 16 apart.
__attribute__((always_inline)) inline simde__m128i ppc_load_pair(const uint8_t* base, uint32_t left, uint32_t right, simde__m128i a, simde__m128i b)
{
    if (right == left + 16) [[likely]]
        return simde_mm_shuffle_epi8(simde_mm_loadu_si128((const simde__m128i*)(base + left)), simde_mm_load_si128((const simde__m128i*)VectorMaskL));
    return simde_mm_or_si128(a, b);
}

inline void ppc_store_bytes(uint8_t* to, const uint8_t* from, uint32_t n)      // n < 16
{
    if (n >= 8) { std::memcpy(to, from, 8); std::memcpy(to + n - 8, from + n - 8, 8); }
    else if (n >= 4) { std::memcpy(to, from, 4); std::memcpy(to + n - 4, from + n - 4, 4); }
    else for (uint32_t i = 0; i < n; ++i) to[i] = from[i];
}

// stvlx: from ea to the end of its block
__attribute__((noinline)) inline void ppc_store_left(uint8_t* base, uint32_t ea, simde__m128i v)
{
    alignas(16) uint8_t bytes[16];
    simde_mm_store_si128((simde__m128i*)bytes, simde_mm_shuffle_epi8(v, simde_mm_load_si128((const simde__m128i*)VectorMaskL)));
    if ((ea & 15) == 0) std::memcpy(base + ea, bytes, 16);
    else ppc_store_bytes(base + ea, bytes, 16 - (ea & 15));
}

// stvrx: from the start of the block to ea
__attribute__((noinline)) inline void ppc_store_right(uint8_t* base, uint32_t ea, simde__m128i v)
{
    const uint32_t n = ea & 15;
    alignas(16) uint8_t bytes[16];
    simde_mm_store_si128((simde__m128i*)bytes, simde_mm_shuffle_epi8(v, simde_mm_load_si128((const simde__m128i*)VectorMaskL)));
    ppc_store_bytes(base + ea - n, bytes + 16 - n, n);
}

__attribute__((always_inline)) inline void ppc_store_pair(uint8_t* base, uint32_t left, uint32_t right, simde__m128i v)
{
    if (right == left + 16) [[likely]]
        simde_mm_storeu_si128((simde__m128i*)(base + left), simde_mm_shuffle_epi8(v, simde_mm_load_si128((const simde__m128i*)VectorMaskL)));
    else { ppc_store_left(base, left, v); ppc_store_right(base, right, v); }
}

inline uint8_t VectorMaskR[] =
{
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
    0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF, 0xFF,
    0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF, 0xFF,
    0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00, 0xFF,
};

inline uint8_t VectorShiftTableL[] =
{
    0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00,
    0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
    0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02,
    0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03,
    0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04,
    0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05,
    0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06,
    0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07,
    0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08,
    0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09,
    0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A,
    0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B,
    0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C,
    0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D,
    0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E,
    0x1E, 0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F,
};

inline uint8_t VectorShiftTableR[] =
{
    0x1F, 0x1E, 0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10,
    0x1E, 0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F,
    0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E,
    0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D,
    0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C,
    0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B,
    0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A,
    0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09,
    0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08,
    0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07,
    0x15, 0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06,
    0x14, 0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05,
    0x13, 0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04,
    0x12, 0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03,
    0x11, 0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02,
    0x10, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
};

inline simde__m128i simde_mm_adds_epu32(simde__m128i a, simde__m128i b)
{
    return simde_mm_add_epi32(a, simde_mm_min_epu32(simde_mm_xor_si128(a, simde_mm_cmpeq_epi32(a, a)), b));
}

inline simde__m128i simde_mm_avg_epi8(simde__m128i a, simde__m128i b)
{
    simde__m128i c = simde_mm_set1_epi8(char(128));
    return simde_mm_xor_si128(c, simde_mm_avg_epu8(simde_mm_xor_si128(c, a), simde_mm_xor_si128(c, b)));
}

inline simde__m128i simde_mm_avg_epi16(simde__m128i a, simde__m128i b)
{
    simde__m128i c = simde_mm_set1_epi16(short(32768));
    return simde_mm_xor_si128(c, simde_mm_avg_epu16(simde_mm_xor_si128(c, a), simde_mm_xor_si128(c, b)));
}

inline simde__m128 simde_mm_cvtepu32_ps_(simde__m128i src1)
{
    simde__m128i xmm1 = simde_mm_add_epi32(src1, simde_mm_set1_epi32(127));
    simde__m128i xmm0 = simde_mm_slli_epi32(src1, 31 - 8);
    xmm0 = simde_mm_srli_epi32(xmm0, 31);
    xmm0 = simde_mm_add_epi32(xmm0, xmm1);
    xmm0 = simde_mm_srai_epi32(xmm0, 8);
    xmm0 = simde_mm_add_epi32(xmm0, simde_mm_set1_epi32(0x4F800000));
    simde__m128 xmm2 = simde_mm_cvtepi32_ps(src1);
    return simde_mm_blendv_ps(xmm2, simde_mm_castsi128_ps(xmm0), simde_mm_castsi128_ps(src1));
}

inline simde__m128i simde_mm_perm_epi8_(simde__m128i a, simde__m128i b, simde__m128i c)
{
    simde__m128i d = simde_mm_set1_epi8(0xF);
    simde__m128i e = simde_mm_sub_epi8(d, simde_mm_and_si128(c, d));
    return simde_mm_blendv_epi8(simde_mm_shuffle_epi8(a, e), simde_mm_shuffle_epi8(b, e), simde_mm_slli_epi32(c, 3));
}

inline simde__m128i simde_mm_cmpgt_epu8(simde__m128i a, simde__m128i b)
{
    simde__m128i c = simde_mm_set1_epi8(char(128));
    return simde_mm_cmpgt_epi8(simde_mm_xor_si128(a, c), simde_mm_xor_si128(b, c));
}

inline simde__m128i simde_mm_cmpgt_epu16(simde__m128i a, simde__m128i b)
{
    simde__m128i c = simde_mm_set1_epi16(short(32768));
    return simde_mm_cmpgt_epi16(simde_mm_xor_si128(a, c), simde_mm_xor_si128(b, c));
}

inline simde__m128i simde_mm_vctsxs(simde__m128 src1)
{
    simde__m128 xmm2 = simde_mm_cmpunord_ps(src1, src1);
    simde__m128i xmm0 = simde_mm_cvttps_epi32(src1);
    simde__m128i xmm1 = simde_mm_cmpeq_epi32(xmm0, simde_mm_set1_epi32(INT_MIN));
    xmm1 = simde_mm_andnot_si128(simde_mm_castps_si128(src1), xmm1);
    simde__m128 dest = simde_mm_blendv_ps(simde_mm_castsi128_ps(xmm0), simde_mm_castsi128_ps(simde_mm_set1_epi32(INT_MAX)), simde_mm_castsi128_ps(xmm1));
    return simde_mm_andnot_si128(simde_mm_castps_si128(xmm2), simde_mm_castps_si128(dest));
}

inline simde__m128i simde_mm_vsr(simde__m128i a, simde__m128i b)
{
    b = simde_mm_srli_epi64(simde_mm_slli_epi64(b, 61), 61);
    return simde_mm_castps_si128(simde_mm_insert_ps(simde_mm_castsi128_ps(simde_mm_srl_epi64(a, b)), simde_mm_castsi128_ps(simde_mm_srl_epi64(simde_mm_srli_si128(a, 4), b)), 0x10));
}

// Estimate instructions as the console computes them (exact_estimates), after Xenia's
// PpcFrsqrte / PpcVrsqrtefpLane (PowerISA table E-5 and the VMX 32-entry interpolated table).
inline uint64_t ppc_frsqrte(uint64_t bits)
{
    const uint32_t sign = uint32_t(bits >> 63);
    const uint32_t exp = uint32_t((bits >> 52) & 0x7FF);
    const uint64_t mantissa = bits & 0x000FFFFFFFFFFFFFULL;
    if (exp == 0x7FF && mantissa != 0) return bits | (1ULL << 51); // NaN: quieted
    if (exp == 0 && mantissa == 0) return sign ? 0xFFF0000000000000ULL : 0x7FF0000000000000ULL;
    if (exp == 0x7FF && !sign) return 0;                            // +inf -> +0
    if (sign) return 0x7FF8000000000000ULL;                         // negative -> default NaN

    int32_t effectiveExp = int32_t(exp);
    uint64_t normMantissa = mantissa;
    if (exp == 0) // denormal: normalise
    {
        const int lz = __builtin_clzll(mantissa);
        normMantissa = mantissa << (lz - 11);
        effectiveExp = 12 - lz;
    }
    static constexpr uint8_t table[] = { 241, 216, 192, 168, 152, 136, 128, 112, 96, 76, 60, 48, 32, 24, 16, 8 };
    const uint32_t index = (((uint32_t(effectiveExp) & 1) << 3) | (uint32_t(normMantissa >> 49) & 7)) ^ 8;
    const uint32_t resultExp = uint32_t(1022 - ((effectiveExp - 1023) >> 1));
    return (uint64_t(resultExp) << 52) | (uint64_t(table[index]) << 44);
}

inline uint32_t ppc_vrsqrtefp(uint32_t bits)
{
    static constexpr uint32_t table[32] = {
        0x0568B4FD, 0x04F3AF97, 0x048DAAA5, 0x0435A618, 0x03E7A1E4, 0x03A29DFE, 0x03659A5C, 0x032E96F8,
        0x02FC93CA, 0x02D090CE, 0x02A88DFE, 0x02838B57, 0x026188D4, 0x02438673, 0x02268431, 0x020B820B,
        0x03D27FFA, 0x03807C29, 0x033878AA, 0x02F97572, 0x02C27279, 0x02926FB7, 0x02666D26, 0x023F6AC0,
        0x021D6881, 0x01FD6665, 0x01E16468, 0x01C76287, 0x01AF60C1, 0x01995F12, 0x01855D79, 0x01735BF4 };
    const uint32_t sign = bits >> 31;
    const uint32_t biasedExp = (bits >> 23) & 0xFF;
    const uint32_t mantissa = bits & 0x007FFFFF;
    if (bits == 0xFF800000u) return 0x7FC00000u;                        // -inf -> NaN
    if (biasedExp == 0) return sign ? 0xFF800000u : 0x7F800000u;        // 0 or denormal (NJ) -> inf
    if (biasedExp == 255) return mantissa == 0 ? 0 : bits | 0x00400000u; // +inf -> 0, NaN quieted
    if (sign) return 0x7FC00000u;                                       // negative -> NaN

    const int32_t unbiasedExp = int32_t(biasedExp) - 127;
    const uint32_t index = ((uint32_t(unbiasedExp << 4) & 16) | (mantissa >> 19)) ^ 16;
    const uint32_t interp = (mantissa >> 9) & 1023;
    int32_t resultExp = (127 - int32_t(biasedExp)) >> 1;
    const uint32_t entry = table[index];
    int32_t raw = int32_t((entry << 10) & 0x3FFFC00u) - int32_t(interp * (entry >> 16));
    if (!(raw & (1 << 25)))
    {
        const uint32_t value = uint32_t(raw) & 0x1FFFFFF;
        const int32_t lz = value == 0 ? 32 : __builtin_clz(value);
        resultExp += 6 - lz;
        raw <<= (lz - 6);
    }
    if ((raw & 5) && (raw & 2))
        raw += 4;
    uint32_t result = uint32_t((resultExp << 23) + 0x3F800000) | ((uint32_t(raw) >> 2) & 0x7FFFFF);
    if (((result >> 23) & 0xFF) == 0 && (result & 0x7FFFFF)) // denormal result flushed (NJ)
        result = 0;
    return result;
}

// vpkd3d128 helpers. Inputs are floats biased so the integer sits in the low mantissa bits
// (3.0f + n / 2^22); max-then-min against those bounds saturates, and a NaN becomes the minimum.
inline uint32_t ppc_pack_clamp(float f, uint32_t minBits, uint32_t maxBits)
{
    float lo, hi;
    __builtin_memcpy(&lo, &minBits, 4);
    __builtin_memcpy(&hi, &maxBits, 4);
    float t = f > lo ? f : lo;
    t = t < hi ? t : hi;
    uint32_t bits;
    __builtin_memcpy(&bits, &t, 4);
    return bits;
}

// float -> Xenos half, as Xenia's emit_fast_f16_pack does it. The Xenos half has no inf or NaN:
// exponent 31 is an ordinary exponent, so the largest value is 131008 (0x7FFF). Anything at or
// above 0x47FFE000 (inf and NaN included) saturates to 0x7FFF, anything below the smallest
// normal half (2^-14) flushes to a signed zero, and the mantissa is truncated.
inline uint16_t ppc_float_to_xenos_half(float f)
{
    uint32_t bits;
    __builtin_memcpy(&bits, &f, 4);
    const uint16_t sign = uint16_t((bits >> 16) & 0x8000);
    const uint32_t a = bits & 0x7FFFFFFF;
    if (a >= 0x47FFE000) return sign | 0x7FFF;
    if (a < 0x38800000) return sign;
    return sign | uint16_t((a - 0x38000000) >> 13);
}

// Xenos half -> float (vupkd3d128 types 3 and 5), the inverse of the above: exponent 31 is an ordinary
// exponent and a denormal half reads as a signed zero, as in Xenia. Added by NUE: ReXenon emits calls to
// this function but leaves it to each port to define.
inline float ppc_half_to_float(uint16_t half)
{
    uint32_t bits = uint32_t(half & 0x8000) << 16;
    if ((half & 0x7C00) != 0) bits |= (uint32_t(half & 0x7FFF) << 13) + 0x38000000;
    float f;
    __builtin_memcpy(&f, &bits, 4);
    return f;
}

#if defined(__aarch64__) || defined(_M_ARM64)
inline uint64_t __rdtsc()
{
    uint64_t ret;
    asm volatile("mrs %0, cntvct_el0\n\t"
                 : "=r"(ret)::"memory");
    return ret;
}
#elif !defined(__x86_64__) && !defined(_M_X64)
#   error "Missing implementation for __rdtsc()"
#endif

// Filler for the indirect-call table's empty slots: a port expands
// PPC_DEFINE_UNMAPPED_FUNCTION(name) in ONE translation unit that sees its own PPC_INDIRECT_MISS
// (if it defines one), and its loader writes &name into every slot no recompiled function maps to,
// before installing its hooks. A call through a bad pointer then reaches PPC_INDIRECT_MISS instead
// of jumping to null, at no cost per call. bctrl leaves the target in ctr, so ctr is passed (0 with
// ctr as a local); for blrl (target in lr, which the call has overwritten) it is only a hint.
#ifndef PPC_CONFIG_CTR_AS_LOCAL
#define PPC_UNMAPPED_TARGET(ctx) uint32_t((ctx).ctr.u32)
#else
#define PPC_UNMAPPED_TARGET(ctx) uint32_t(0)
#endif
#define PPC_DEFINE_UNMAPPED_FUNCTION(name)     PPC_FUNC(name) { (void)ctx; (void)base; PPC_INDIRECT_MISS(PPC_UNMAPPED_TARGET(ctx)); }

#endif
