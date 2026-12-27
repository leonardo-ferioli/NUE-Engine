// The calling convention of PlayStation 3 programs (64-bit PowerPC ELF ABI with 32-bit pointers), both ways, from the signature of a C++ function.
//
//   int32_t cellPadGetData(uint32_t port, CellPadData* data);    // T*: the guest's pointer as a host pointer, null stays null
//   table.set(address, ppc_any<PPCContextCell>(adapt_cell<&cellPadGetData>));
//   call_cell<int32_t>(ctx, base, callback, a, b);               // `callback` is what the guest calls a function pointer: the address of a descriptor
//
// Every argument has a place of 8 bytes: the first eight are r3-r10, the others lie on the stack from 48(r1) on. float and double go to f1-f13 and still take their
// place. Results: r3 (all 64 bits, a signed 32-bit value extended) or f1. r1, r2 (the module's TOC), r13 and r14-r31, f14-f31, v20-v31 are kept.
// A function pointer is the address of { be32 code; be32 toc; }.
#pragma once
#include "nue_legacy/ppc/big_endian.hpp"
#include "nue_legacy/ppc/context.h"

#include <tuple>
#include <utility>

namespace nue::legacy::ppc {

struct Descriptor { be<uint32_t> code, toc; };

class ArgsCell {
public:
    ArgsCell(PPCContextCell& ctx, uint8_t* base) : ctx_(ctx), base_(base) {}
    uint64_t doubleword() {
        const uint32_t i = place_++;
        return i < 8 ? ctx_.r[3 + i].u64 : from_be<uint64_t>(base_ + ctx_.r1.u32 + 48 + 8 * i);
    }
    double real() {
        const uint32_t i = place_++;
        return fpr_ <= 13 ? ctx_.f[fpr_++].f64 : from_be<double>(base_ + ctx_.r1.u32 + 48 + 8 * i);
    }
    template <class T> T get() {
        if constexpr (std::is_same_v<T, bool>) return uint8_t(doubleword()) != 0;
        else if constexpr (std::is_floating_point_v<T>) return T(real());
        else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(to_host<std::remove_cv_t<std::remove_pointer_t<T>>>(base_, uint32_t(doubleword())));
        else if constexpr (requires(T t) { t.address; }) return T{uint32_t(doubleword())};
        else { static_assert(sizeof(T) <= 8 && (std::is_integral_v<T> || std::is_enum_v<T>), "pass it by pointer"); return T(doubleword()); }
    }
    PPCContextCell& context() const { return ctx_; }
    uint8_t* base() const { return base_; }
private:
    PPCContextCell& ctx_;
    uint8_t* base_;
    uint32_t place_ = 0, fpr_ = 1;
};

// The arguments behind `...`: a last parameter of this type continues where the named ones ended. A double in `...` is read from its place, where the caller puts
// it too. va_list in the guest is a pointer to the next place.
class VarArgsCell {
public:
    explicit VarArgsCell(const ArgsCell& at) : args_(at) {}
    template <class T> T get() {
        if constexpr (std::is_floating_point_v<T>) return T(std::bit_cast<double>(args_.doubleword()));
        else return args_.get<T>();
    }
private:
    ArgsCell args_;
};
class VaListCell {                                              // what v*printf gets: the address of the next place, which the caller's list keeps
public:
    VaListCell(const uint8_t* base, uint32_t address) : base_(base), at_(address) {}
    uint32_t word() { return uint32_t(doubleword()); }
    uint64_t doubleword() { const uint64_t v = from_be<uint64_t>(base_ + at_); at_ += 8; return v; }
    double real() { return std::bit_cast<double>(doubleword()); }
    uint32_t address() const { return at_; }
private:
    const uint8_t* base_;
    uint32_t at_;
};

inline void set_result_cell(PPCContextCell& ctx, uint8_t* base, auto value) {
    using T = decltype(value);
    if constexpr (std::is_floating_point_v<T>) ctx.f1.f64 = double(value);
    else if constexpr (std::is_pointer_v<T>) ctx.r3.u64 = to_guest(base, value);
    else if constexpr (requires { value.address; }) ctx.r3.u64 = uint32_t(value.address);
    else if constexpr (std::is_enum_v<T>) ctx.r3.s64 = int64_t(std::underlying_type_t<T>(value));
    else if constexpr (std::is_signed_v<T>) ctx.r3.s64 = int64_t(value);
    else ctx.r3.u64 = uint64_t(value);
}

namespace detail {
template <auto F> struct ThunkCell;
template <class R, class... A, R (*F)(A...)> struct ThunkCell<F> {
    static void run(PPCContextCell& ctx, uint8_t* base) {
        [[maybe_unused]] ArgsCell args(ctx, base);
        std::tuple<A...> values{one<A>(args)...};
        if constexpr (std::is_void_v<R>) std::apply(F, std::move(values));
        else set_result_cell(ctx, base, std::apply(F, std::move(values)));
    }
private:
    template <class T> static decltype(auto) one(ArgsCell& args) {
        if constexpr (std::is_same_v<T, PPCContextCell&>) return (args.context());
        else if constexpr (std::is_same_v<T, VarArgsCell>) return VarArgsCell(args);
        else return args.get<T>();
    }
};
}  // namespace detail

template <auto F> inline constexpr PPCFunctionCell* adapt_cell = &detail::ThunkCell<F>::run;

// Calls guest code at an address, with a TOC. The guest's stack is used below its present top and is as before afterwards.
template <class R = void, class... A> inline R call_cell_code(PPCContextCell& ctx, uint8_t* base, uint32_t code, uint32_t toc, A... args) {
    const uint64_t r1 = ctx.r1.u64, r2 = ctx.r2.u64, lr = ctx.lr;
    constexpr uint32_t kFrame = (48 + 8 * uint32_t(sizeof...(A) < 8 ? 8 : sizeof...(A)) + 15) & ~15u;
    ctx.r1.u64 = (uint32_t(r1) - kFrame) & ~15u;
    uint32_t place = 0, fpr = 1;
    [[maybe_unused]] auto put = [&](auto v) {
        using T = decltype(v);
        const uint32_t i = place++;
        uint64_t word;
        if constexpr (std::is_floating_point_v<T>) { word = std::bit_cast<uint64_t>(double(v)); if (fpr <= 13) ctx.f[fpr++].f64 = double(v); }
        else if constexpr (std::is_pointer_v<T>) word = to_guest(base, v);
        else if constexpr (requires { v.address; }) word = uint32_t(v.address);
        else if constexpr (std::is_enum_v<T>) word = uint64_t(int64_t(std::underlying_type_t<T>(v)));
        else if constexpr (std::is_signed_v<T>) word = uint64_t(int64_t(v));
        else word = uint64_t(v);
        if (i < 8) ctx.r[3 + i].u64 = word;
        else to_be<uint64_t>(base + ctx.r1.u32 + 48 + 8 * i, word);
    };
    (put(args), ...);
    to_be<uint64_t>(base + ctx.r1.u32, r1);
    ctx.r2.u64 = toc;
    ctx.lr = 0;
    ppc_call(ctx, base, code);
    ctx.r1.u64 = r1;
    ctx.r2.u64 = r2;
    ctx.lr = lr;
    if constexpr (std::is_floating_point_v<R>) return R(ctx.f1.f64);
    else if constexpr (std::is_pointer_v<R>) return reinterpret_cast<R>(to_host<std::remove_pointer_t<R>>(base, ctx.r3.u32));
    else if constexpr (std::is_same_v<R, bool>) return ctx.r3.u8 != 0;
    else if constexpr (!std::is_void_v<R>) return R(ctx.r3.u64);
}
template <class R = void, class... A> inline R call_cell(PPCContextCell& ctx, uint8_t* base, uint32_t descriptor, A... args) {
    const Descriptor* d = to_host<Descriptor>(base, descriptor);
    if (!d) return call_cell_code<R>(ctx, base, 0, 0, args...);         // stops with "no function at 0"
    return call_cell_code<R>(ctx, base, d->code, d->toc, args...);
}

}  // namespace nue::legacy::ppc
