// The calling convention of GameCube, Wii and Wii U programs (PowerPC EABI), both ways, from the signature of a C++ function.
//
//   uint32_t OSGetCoreId(PPCContext750& ctx);                    // a first parameter of this type is the context, not an argument of the guest
//   int FSOpenFile(FSClient* c, const char* path, BePtr<..>* h, uint32_t errors);    // T*: the guest's pointer as a host pointer, null stays null
//   table.set(address, ppc_any<PPCContext750>(adapt750<&FSOpenFile>));
//   int r = call750<int>(ctx, base, callback, a, 2.0f);          // the host calls the guest
//
// Integers of 32 bits and less travel in r3-r10, then in words on the stack from 8(r1). 64-bit ones take two registers that start at an odd one (high word first),
// or 8 aligned bytes. float and double travel in f1-f8. Results: r3, r3:r4 or f1. r1, r2 (small data 2), r13 (small data) and r14-r31, f14-f31 are kept.
#pragma once
#include "nue_legacy/ppc/big_endian.hpp"
#include "nue_legacy/ppc/context.h"

#include <tuple>
#include <utility>

namespace nue::legacy::ppc {

// The arguments of a call that has just arrived, one after the other. Read them all before calling the guest.
class Args750 {
public:
    Args750(PPCContext750& ctx, uint8_t* base) : ctx_(ctx), base_(base) {}

    uint32_t word() {
        if (gpr_ <= 10) return ctx_.r[gpr_++].u32;
        const uint32_t v = from_be<uint32_t>(base_ + ctx_.r1.u32 + stack_);
        stack_ += 4;
        return v;
    }
    uint64_t doubleword() {
        if (gpr_ <= 10) gpr_ += (gpr_ & 1) == 0;                // r4 -> r5; r10 -> the stack
        if (gpr_ <= 9) { const uint64_t v = uint64_t(ctx_.r[gpr_].u32) << 32 | ctx_.r[gpr_ + 1].u32; gpr_ += 2; return v; }
        stack_ = (stack_ + 7) & ~7u;
        const uint64_t v = from_be<uint64_t>(base_ + ctx_.r1.u32 + stack_);
        stack_ += 8;
        return v;
    }
    double real() {
        if (fpr_ <= 8) return ctx_.f[fpr_++].f64;
        stack_ = (stack_ + 7) & ~7u;
        const double v = from_be<double>(base_ + ctx_.r1.u32 + stack_);
        stack_ += 8;
        return v;
    }
    template <class T> T get() {
        if constexpr (std::is_same_v<T, bool>) return word() != 0;
        else if constexpr (std::is_floating_point_v<T>) return T(real());
        else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(to_host<std::remove_cv_t<std::remove_pointer_t<T>>>(base_, word()));
        else if constexpr (requires(T t) { t.address; }) return T{word()};
        else if constexpr (sizeof(T) == 8) return T(doubleword());
        else { static_assert(sizeof(T) <= 4 && (std::is_integral_v<T> || std::is_enum_v<T>), "pass it by pointer"); return T(word()); }
    }
    PPCContext750& context() const { return ctx_; }
    uint8_t* base() const { return base_; }

private:
    PPCContext750& ctx_;
    uint8_t* base_;
    uint32_t gpr_ = 3, fpr_ = 1, stack_ = 8;
};

// The arguments behind `...`: a last parameter of this type continues where the named ones ended. va_list in the guest is VaList750.
class VarArgs750 {
public:
    explicit VarArgs750(const Args750& at) : args_(at) {}
    template <class T> T get() { return args_.get<T>(); }
private:
    Args750 args_;
};
struct VaListTag750 { uint8_t gpr, fpr; uint8_t pad[2]; be<uint32_t> overflow, registers; };      // `registers`: r3-r10, then f1-f8 as doubles
class VaList750 {                                                                                   // what v*printf gets: reads and moves the guest's list
public:
    VaList750(uint8_t* base, VaListTag750* list) : base_(base), list_(list) {}
    uint32_t word();
    uint64_t doubleword();
    double real();
private:
    uint8_t* base_;
    VaListTag750* list_;
};

inline void set_result750(PPCContext750& ctx, uint8_t* base, auto value) {
    using T = decltype(value);
    if constexpr (std::is_floating_point_v<T>) { ctx.f1.f64 = double(value); if constexpr (sizeof(T) == 4) ctx.f1.ps1 = double(value); }
    else if constexpr (std::is_pointer_v<T>) ctx.r3.u64 = to_guest(base, value);
    else if constexpr (requires { value.address; }) ctx.r3.u64 = uint32_t(value.address);
    else if constexpr (sizeof(T) == 8) { ctx.r3.u64 = uint64_t(value) >> 32; ctx.r4.u64 = uint32_t(uint64_t(value)); }
    else if constexpr (std::is_same_v<T, bool>) ctx.r3.u64 = value ? 1 : 0;
    else ctx.r3.u64 = uint32_t(value);
}

namespace detail {
template <auto F> struct Thunk750;
template <class R, class... A, R (*F)(A...)> struct Thunk750<F> {
    static void run(PPCContext750& ctx, uint8_t* base) {
        [[maybe_unused]] Args750 args(ctx, base);
        std::tuple<A...> values{one<A>(args)...};                                       // braces: from left to right
        if constexpr (std::is_void_v<R>) std::apply(F, std::move(values));
        else set_result750(ctx, base, std::apply(F, std::move(values)));
    }
private:
    template <class T> static decltype(auto) one(Args750& args) {
        if constexpr (std::is_same_v<T, PPCContext750&>) return (args.context());
        else if constexpr (std::is_same_v<T, VarArgs750>) return VarArgs750(args);
        else return args.get<T>();
    }
};
}  // namespace detail

// The function the guest calls, made from F.
template <auto F> inline constexpr PPCFunction750* adapt750 = &detail::Thunk750<F>::run;

// Calls a guest function (its address) from host code. The guest's stack is used below its present top and is as before afterwards.
template <class R = void, class... A> inline R call750(PPCContext750& ctx, uint8_t* base, uint32_t address, A... args) {
    const uint64_t r1 = ctx.r1.u64, lr = ctx.lr;
    uint32_t gpr = 3, fpr = 1, stack = 8;
    uint8_t words[8 + 16 * (sizeof...(A) + 1)] = {};
    [[maybe_unused]] auto put_word = [&](uint32_t v) { if (gpr <= 10) ctx.r[gpr++].u64 = v; else { to_be<uint32_t>(words + stack, v); stack += 4; } };
    [[maybe_unused]] auto put = [&](auto v) {
        using T = decltype(v);
        if constexpr (std::is_floating_point_v<T>) {
            if (fpr <= 8) { ctx.f[fpr].f64 = double(v); ctx.f[fpr++].ps1 = double(v); }
            else { stack = (stack + 7) & ~7u; to_be<double>(words + stack, double(v)); stack += 8; }
        } else if constexpr (std::is_pointer_v<T>) put_word(to_guest(base, v));
        else if constexpr (requires { v.address; }) put_word(uint32_t(v.address));
        else if constexpr (sizeof(T) == 8) {
            if (gpr <= 10) gpr += (gpr & 1) == 0;
            if (gpr > 10) stack = (stack + 7) & ~7u;
            put_word(uint32_t(uint64_t(v) >> 32));
            put_word(uint32_t(uint64_t(v)));
        } else put_word(uint32_t(v));
    };
    (put(args), ...);
    ctx.r1.u64 = (uint32_t(r1) - ((stack + 15) & ~15u)) & ~15u;
    std::memcpy(base + ctx.r1.u32, words, stack);
    to_be<uint32_t>(base + ctx.r1.u32, uint32_t(r1));                                   // the back chain
    ctx.lr = 0;
    ppc_call(ctx, base, address);
    ctx.r1.u64 = r1;
    ctx.lr = lr;
    if constexpr (std::is_floating_point_v<R>) return R(ctx.f1.f64);
    else if constexpr (std::is_pointer_v<R>) return reinterpret_cast<R>(to_host<std::remove_pointer_t<R>>(base, ctx.r3.u32));
    else if constexpr (std::is_same_v<R, bool>) return ctx.r3.u32 != 0;
    else if constexpr (!std::is_void_v<R>) {
        if constexpr (sizeof(R) == 8) return R(uint64_t(ctx.r3.u32) << 32 | ctx.r4.u32);
        else return R(ctx.r3.u32);
    }
}

}  // namespace nue::legacy::ppc
