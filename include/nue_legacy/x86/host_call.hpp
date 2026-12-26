// Calls between the guest and host C++, with the conventions of 32-bit Windows programs.
//
//   Guest calls host:  table.set(address, &host_function<&KeSetEvent, Convention::Stdcall>, kFunctionPlain, "KeSetEvent");
//                      int32_t KeSetEvent(X86Context& ctx, Guest<KEVENT> event, int32_t increment, uint8_t wait)
//   Host calls guest:  uint32_t eax = call_guest(ctx, routine, {dpc, context, argument1, argument2});
//
// A host function may take the context as its first parameter; it does not count as an argument. Arguments are integers and enumerations up to 64 bits, float, double,
// Guest<T> (a pointer of the guest) and, last, VarArgs. Results: void, the same types; a double comes back in st(0).
// While it runs, ctx.esp points at the guest's return address, and guest code it calls runs below it. A guest exception crosses it as a C++ exception.
#pragma once
#include "nue_legacy/x86/calls.h"
#include "nue_legacy/x86/x87.h"

#include <initializer_list>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::x86 {

enum class Convention : uint8_t { Stdcall, Cdecl, Fastcall, Thiscall };       // Fastcall: ecx, edx, then the stack. Thiscall: ecx, then the stack

// A pointer of the guest: 32 bits, and a host pointer when asked with the base. Small and trivial, so it can stand in structures the guest reads.
template <class T> struct Guest {
    uint32_t address = 0;
    explicit operator bool() const { return address != 0; }
    T* in(uint8_t* base) const { return reinterpret_cast<T*>(base + address); }
    T* in(const X86Context& ctx) const { return in(ctx.base); }
    template <class U> Guest<U> as() const { return {address}; }
    Guest offset(uint32_t elements) const { return {address + elements * uint32_t(sizeof(T))}; }
    bool operator==(const Guest&) const = default;
};
template <> struct Guest<void> {
    uint32_t address = 0;
    explicit operator bool() const { return address != 0; }
    uint8_t* in(uint8_t* base) const { return base + address; }
    uint8_t* in(const X86Context& ctx) const { return ctx.base + address; }
    template <class U> Guest<U> as() const { return {address}; }
    bool operator==(const Guest&) const = default;
};

// The arguments after the last named one: `args.next<uint32_t>()`, `args.next<double>()` (a float arrives as a double). Also a va_list of the guest, by its address.
class VarArgs {
public:
    VarArgs(uint8_t* base, uint32_t address) : base_(base), address_(address) {}
    template <class T> T next() {
        const T v = x86_ram_load<T>(base_, address_);
        address_ += (uint32_t(sizeof(T)) + 3) & ~3u;
        return v;
    }
    uint32_t address() const { return address_; }
private:
    uint8_t* base_;
    uint32_t address_;
};

namespace detail {

template <class T> inline constexpr uint32_t words = std::is_same_v<T, VarArgs> ? 0 : uint32_t((sizeof(T) + 3) / 4);

struct Reader {
    X86Context& ctx;
    uint32_t stack;             // address of the next argument on the stack
    unsigned registers;         // that carry arguments: ecx, then edx
    unsigned used = 0;
    template <class T> T take() {
        if constexpr (std::is_same_v<T, VarArgs>) return VarArgs(ctx.base, stack);
        else {
            T out;
            if constexpr (sizeof(T) <= 4 && !std::is_floating_point_v<T>) {
                if (used < registers) {
                    const uint32_t v = used++ == 0 ? ctx.ecx.u32 : ctx.edx.u32;
                    std::memcpy(static_cast<void*>(&out), &v, sizeof(T));
                    return out;
                }
            }
            std::memcpy(static_cast<void*>(&out), ctx.base + stack, sizeof(T));
            stack += words<T> * 4;
            return out;
        }
    }
};

template <class R> X86_INLINE void give(X86Context& ctx, R value) {
    if constexpr (std::is_floating_point_v<R>) x87_push(ctx, double(value));
    else if constexpr (sizeof(R) == 8) { uint64_t v; std::memcpy(&v, &value, 8); ctx.eax.u32 = uint32_t(v); ctx.edx.u32 = uint32_t(v >> 32); }
    else if constexpr (std::is_same_v<R, bool>) ctx.eax.u32 = value;
    else if constexpr (std::is_integral_v<R>) ctx.eax.u32 = uint32_t(value);                                // small signed values extend, as compilers do
    else if constexpr (std::is_enum_v<R>) ctx.eax.u32 = uint32_t(static_cast<std::underlying_type_t<R>>(value));
    else { static_assert(sizeof(R) == 4, "a result is an integer, a Guest pointer, float or double"); uint32_t v; std::memcpy(&v, &value, 4); ctx.eax.u32 = v; }
}

// Bytes of arguments on the stack: what the callee removes in Stdcall, Fastcall and Thiscall.
template <Convention C, class... A> constexpr uint32_t stack_bytes() {
    unsigned registers = C == Convention::Fastcall ? 2 : C == Convention::Thiscall ? 1 : 0;
    uint32_t bytes = 0;
    ((sizeof(A) <= 4 && !std::is_floating_point_v<A> && !std::is_same_v<A, VarArgs> && registers ? void(--registers) : void(bytes += words<A> * 4)), ...);
    return bytes;
}

template <class F> struct Signature;
template <class R, class... A> struct Signature<R (*)(X86Context&, A...)> {
    template <Convention C> static constexpr uint32_t bytes() { return stack_bytes<C, A...>(); }
    static constexpr uint32_t total() { return (0 + ... + (words<A> * 4)); }                                  // registers included: the number after @ in a name
    template <auto Function, Convention C> static void call(X86Context& ctx) {
        constexpr unsigned kRegisters = C == Convention::Fastcall ? 2 : C == Convention::Thiscall ? 1 : 0;
        [[maybe_unused]] Reader reader{ctx, ctx.esp.u32 + 4, kRegisters};
        std::tuple<A...> arguments{reader.template take<A>()...};                                             // braces: in order
        if constexpr (std::is_void_v<R>) std::apply([&](A... a) { Function(ctx, a...); }, std::move(arguments));
        else give<R>(ctx, std::apply([&](A... a) { return Function(ctx, a...); }, std::move(arguments)));
    }
};
template <class R, class... A> struct Signature<R (*)(A...)> {
    template <Convention C> static constexpr uint32_t bytes() { return stack_bytes<C, A...>(); }
    static constexpr uint32_t total() { return (0 + ... + (words<A> * 4)); }
    template <auto Function, Convention C> static void call(X86Context& ctx) {
        constexpr unsigned kRegisters = C == Convention::Fastcall ? 2 : C == Convention::Thiscall ? 1 : 0;
        [[maybe_unused]] Reader reader{ctx, ctx.esp.u32 + 4, kRegisters};
        std::tuple<A...> arguments{reader.template take<A>()...};
        if constexpr (std::is_void_v<R>) std::apply([](A... a) { Function(a...); }, std::move(arguments));
        else give<R>(ctx, std::apply([](A... a) { return Function(a...); }, std::move(arguments)));
    }
};

}  // namespace detail

// Bytes of arguments of a host function, as in the decorated name Name@bytes.
template <auto Function> inline constexpr uint32_t argument_bytes = detail::Signature<decltype(Function)>::total();

// The X86Function that reads the arguments, calls `Function`, stores the result, and returns to the guest.
template <auto Function, Convention C = Convention::Stdcall> void host_function(X86Context& __restrict ctx, uint8_t*) {
    using S = detail::Signature<decltype(Function)>;
    S::template call<Function, C>(ctx);
    ctx.esp.u32 += 4 + (C == Convention::Cdecl ? 0 : S::template bytes<C>());
}

// The return address the guest finds when the host called it. Nothing is ever there.
inline constexpr uint32_t kReturnToHost = 0xFFFFFFF0u;

// Calls the guest at `target` with 32-bit words as arguments, first one first, on the stack of `ctx`, and returns eax (edx in ctx.edx). ebx, esi, edi and ebp are the
// callee's to keep, esp is put back here. Fastcall and Thiscall: set ctx.ecx and ctx.edx before.
uint32_t call_guest(X86Context& ctx, uint32_t target, std::initializer_list<uint32_t> arguments);
uint32_t call_guest(X86Context& ctx, uint32_t target, const uint32_t* arguments, uint32_t count);

}  // namespace nue::legacy::x86
