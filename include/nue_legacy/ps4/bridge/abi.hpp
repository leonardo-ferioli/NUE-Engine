// Host functions that recompiled PlayStation 4 code calls, and guest functions that the host calls: the System V AMD64 calling convention, from C++ signatures.
//
//   int32_t sceKernelUsleep(uint32_t us);                      a host function is an ordinary one
//   uint64_t a = host<&sceKernelUsleep>("sceKernelUsleep");    its address for the guest (import tables do this: library.hpp)
//   int r = call_guest<int>(c, comparator, a, b);              the guest's, from a host function that received `X64Context& c`, or with current() (thread.hpp)
//
// Guest pointers are host pointers. Types have the size the console gives them: `long` and `size_t` are 64 bits, so write int64_t and uint64_t; `wchar_t` is char32_t;
// `long double` is the 80-bit type and no host function takes one. A first parameter `X64Context&` is not an argument: it receives the context.
//
// Arguments: integers and pointers in rdi rsi rdx rcx r8 r9, floats in xmm0-7, counted apart, then the stack. A structure of up to 16 bytes travels in registers by
// eightbytes, integers unless Aggregate says otherwise; a larger one lies on the stack, and as a result it goes where a hidden first argument points.
#pragma once
#include "nue_legacy/x64/runtime.hpp"

#include <cstring>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::ps4 {

using x64::RAX; using x64::RCX; using x64::RDX; using x64::RBX; using x64::RSP; using x64::RBP; using x64::RSI; using x64::RDI;
using x64::R8; using x64::R9; using x64::R10; using x64::R11; using x64::R12; using x64::R13; using x64::R14; using x64::R15;

// How the two halves of a structure of up to 16 bytes travel. The default is right for anything with an integer or a pointer in each half. For others, before use:
//   template <> struct nue::legacy::ps4::Aggregate<Vector2> { static constexpr Part parts[2] = {Part::Sse, Part::None}; };       // two floats in one register
enum class Part : uint8_t { None, Integer, Sse, SseUp };          // SseUp: the upper half of the same vector register (__m128)
template <class T> struct Aggregate { static constexpr Part parts[2] = {Part::Integer, sizeof(T) > 8 ? Part::Integer : Part::None}; };

class VarArgs;

// Reads the arguments of the host function that is running, in order. Read them all before calling the guest.
class Arguments {
public:
    explicit Arguments(X64Context& c) : c_(&c), stack_(c.r[RSP] + 8) {}

    uint64_t integer() { return integers_ < 6 ? c_->r[kIntegers[integers_++]] : word(); }
    template <class T> T real() {                                 // float, double
        T v;
        if (reals_ < 8) std::memcpy(&v, &c_->v[reals_++], sizeof v);
        else { const uint64_t w = word(); std::memcpy(&v, &w, sizeof v); }
        return v;
    }
    template <class T> decltype(auto) next() {
        if constexpr (std::is_reference_v<T>) return static_cast<T>(*reinterpret_cast<std::remove_reference_t<T>*>(static_cast<uintptr_t>(integer())));
        else if constexpr (std::is_same_v<T, VarArgs>) return T(*this);
        else return value<T>();
    }

private:
    static constexpr unsigned kIntegers[6] = {RDI, RSI, RDX, RCX, R8, R9};
    uint64_t word() { const uint64_t w = x64_load_plain<uint64_t>(stack_); stack_ += 8; return w; }
    template <class T> T value() {
        static_assert(std::is_trivially_copyable_v<T>, "pass it by pointer");
        T v;
        if constexpr (std::is_floating_point_v<T>) { static_assert(sizeof(T) <= 8, "no host function takes a long double"); return real<T>(); }
        else if constexpr (std::is_same_v<T, bool>) return (integer() & 0xFF) != 0;
        else if constexpr (!std::is_class_v<T> && !std::is_union_v<T>) { const uint64_t w = integer(); std::memcpy(&v, &w, sizeof v); }
        else {
            constexpr const Part* parts = Aggregate<T>::parts;
            unsigned needs_integer = 0, needs_real = 0;
            if constexpr (sizeof(T) <= 16)
                for (int i = 0; i < 2; ++i) { needs_integer += parts[i] == Part::Integer; needs_real += parts[i] == Part::Sse; }
            if (sizeof(T) > 16 || integers_ + needs_integer > 6 || reals_ + needs_real > 8) {        // all of it on the stack
                if constexpr (alignof(T) >= 16) stack_ = (stack_ + 15) & ~uint64_t(15);
                std::memcpy(&v, X64_MEM(stack_), sizeof v);
                stack_ += (sizeof(T) + 7) & ~uint64_t(7);
            } else {
                uint64_t words[2] = {};
                for (int i = 0; i < 2; ++i) {
                    if (parts[i] == Part::Integer) words[i] = c_->r[kIntegers[integers_++]];
                    if (parts[i] == Part::Sse) words[i] = c_->v[reals_++].q[0];
                    if (parts[i] == Part::SseUp) words[i] = c_->v[reals_ - 1].q[1];
                }
                std::memcpy(&v, words, sizeof v);
            }
        }
        return v;
    }
    X64Context* c_;
    uint64_t stack_;
    unsigned integers_ = 0, reals_ = 0;
};

// `va_list` of the guest: what a function like vprintf receives a pointer to.
struct GuestVaList { uint32_t gp_offset, fp_offset; uint64_t overflow_arg_area, reg_save_area; };
static_assert(sizeof(GuestVaList) == 24);

// The arguments of a `...`, for a host function that declares VarArgs last:   int32_t sceKernelPrintf(const char* format, VarArgs args)  { args.get<int>(); ... }
// or from a va_list:  VarArgs args(*list);
class VarArgs {
public:
    explicit VarArgs(const Arguments& rest) : rest_(rest) {}
    explicit VarArgs(GuestVaList& list) : rest_(empty()), list_(&list) {}
    template <class T> T get() {
        if (!list_) return static_cast<T>(rest_.next<T>());
        uint64_t w = 0;
        if constexpr (std::is_floating_point_v<T>) {
            static_assert(sizeof(T) == 8, "a float in `...` is a double");
            if (list_->fp_offset + 16 <= 176) { w = x64_load_plain<uint64_t>(list_->reg_save_area + list_->fp_offset); list_->fp_offset += 16; }
            else w = overflow();
        } else {
            static_assert(sizeof(T) <= 8 && !std::is_class_v<T>);
            if (list_->gp_offset + 8 <= 48) { w = x64_load_plain<uint64_t>(list_->reg_save_area + list_->gp_offset); list_->gp_offset += 8; }
            else w = overflow();
        }
        T v;
        std::memcpy(&v, &w, sizeof v);
        return v;
    }
private:
    static Arguments empty() { static X64Context none{}; return Arguments(none); }
    uint64_t overflow() { const uint64_t w = x64_load_plain<uint64_t>(list_->overflow_arg_area); list_->overflow_arg_area += 8; return w; }
    Arguments rest_;
    GuestVaList* list_ = nullptr;
};

template <class R> inline constexpr bool result_in_memory = (std::is_class_v<R> || std::is_union_v<R>) && sizeof(R) > 16;
template <> inline constexpr bool result_in_memory<void> = false;

template <class T> inline void set_result(X64Context& c, const T& value) {
    static_assert(std::is_trivially_copyable_v<T> && !result_in_memory<T>);
    if constexpr (std::is_floating_point_v<T>) std::memcpy(&c.v[0], &value, sizeof value);
    else {
        uint64_t words[2] = {};
        std::memcpy(words, &value, sizeof value);
        if constexpr (std::is_class_v<T> || std::is_union_v<T>) {
            unsigned integers = 0, reals = 0;
            for (int i = 0; i < 2; ++i) {
                const Part p = Aggregate<T>::parts[i];
                if (p == Part::Integer) c.r[integers++ ? RDX : RAX] = words[i];
                if (p == Part::Sse) c.v[reals++].q[0] = words[i];
                if (p == Part::SseUp) c.v[reals - 1].q[1] = words[i];
            }
        } else c.r[RAX] = words[0];
    }
}
inline void return_to_guest(X64Context& c) { c.r[RSP] += 8; }       // `ret`

// ---------------------------------------------------------------------------------------------------- host function -> guest address
namespace detail {

template <class T> inline constexpr bool is_context = std::is_same_v<T, X64Context&>;
template <class T> decltype(auto) take(X64Context& c, Arguments& a) {
    if constexpr (is_context<T>) return static_cast<X64Context&>(c);
    else return a.next<T>();
}

template <auto F> struct Thunk;
template <class R, class... A, R (*F)(A...)> struct Thunk<F> {
    static void run(X64Context& c) {
        Arguments arguments(c);
        if constexpr (result_in_memory<R>) {
            const uint64_t where = arguments.integer();
            std::tuple<A...> values{take<A>(c, arguments)...};
            const R result = std::apply(F, values);
            std::memcpy(X64_MEM(where), &result, sizeof result);
            c.r[RAX] = where;
        } else {
            std::tuple<A...> values{take<A>(c, arguments)...};       // braces: left to right, which is what the convention needs
            if constexpr (std::is_void_v<R>) std::apply(F, values);
            else { const R result = std::apply(F, values); set_result(c, result); }
        }
        return_to_guest(c);
    }
};
template <class R, class... A, R (*F)(A...) noexcept> struct Thunk<F> : Thunk<static_cast<R (*)(A...)>(F)> {};

}  // namespace detail

template <auto F> inline constexpr X64Function* adapt = &detail::Thunk<F>::run;        // reads F's arguments, calls it, returns to the guest

// The address of F for the guest; always the same one.
template <auto F> inline uint64_t host(const char* name = "") {
    static const uint64_t address = x64::add_host(adapt<F>, name);
    return address;
}

// ---------------------------------------------------------------------------------------------------- host -> guest
// Uses the guest's stack below its present top (and below its red zone) and leaves it as it was. An exception of the title and the end of a thread cross the host
// function as C++ exceptions: keep locks in objects that release themselves, no `noexcept`, no `catch (...)` that does not throw again.
template <class R = void, class... A> inline R call_guest(X64Context& c, uint64_t target, A... arguments) {
    static_assert(!result_in_memory<R>, "pass the address of the result as the first argument");
    uint64_t words[6 + 32] = {}, stack[32];
    unsigned integers = 0, reals = 0, on_stack = 0;
    const auto put_word = [&](uint64_t w) { if (integers < 6) words[integers++] = w; else stack[on_stack++] = w; };
    [[maybe_unused]] const auto put = [&](auto value) {
        using T = decltype(value);
        static_assert(std::is_trivially_copyable_v<T> && sizeof(T) <= 8 && !std::is_class_v<T>, "pass a pointer to it");
        uint64_t w = 0;
        std::memcpy(&w, &value, sizeof value);
        if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) w = static_cast<uint64_t>(static_cast<int64_t>(value));
        if constexpr (std::is_floating_point_v<T>) { if (reals < 8) { c.v[reals] = V256{}; c.v[reals++].q[0] = w; } else stack[on_stack++] = w; }
        else put_word(w);
    };
    static_assert(sizeof...(A) <= 32);
    (put(arguments), ...);
    for (unsigned i = 0; i < on_stack; ++i) words[6 + i] = stack[i];
    c.r[RAX] = reals;                                                  // a function with `...` reads how many vector registers are used
    [[maybe_unused]] const uint64_t rax = x64::enter(x64::Abi::SysV, c, target, words, on_stack ? 6 + on_stack : integers);
    if constexpr (!std::is_void_v<R>) {
        R result;
        if constexpr (std::is_same_v<R, bool>) result = (rax & 0xFF) != 0;
        else if constexpr (std::is_floating_point_v<R>) std::memcpy(&result, &c.v[0], sizeof result);
        else { static_assert(sizeof(R) <= 8); std::memcpy(&result, &rax, sizeof result); }
        return result;
    }
}
template <class R = void, class... A> inline R call_guest(X64Context& c, const void* target, A... arguments) {
    return call_guest<R>(c, reinterpret_cast<uint64_t>(target), arguments...);
}

}  // namespace nue::legacy::ps4
