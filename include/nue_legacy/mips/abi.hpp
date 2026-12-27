// Between C++ functions of the host and the calling conventions of the four consoles.
//
//   struct Env { using Context = AllegrexContext; using Memory = psp::Memory; static constexpr Abi abi = Abi::eabi32; };      one per console, in its bridge
//
//   Function<Context>* f = &guest_function<Env, &my_function>;                 goes in a FunctionTable, an import slot or a library table
//   int r = call_guest<Env, int>(ctx, base, address, a, b);                    from a host function that received ctx, or from a thread that owns it
//
// my_function's parameters are read as the guest passed them. A first parameter `Context&` receives the context and is no argument of the guest. `T*` is a guest pointer, folded and
// null when it was 0: the structures it points to are made of le<T> / be<T> (endian.hpp). A guest address that must stay a number is a uint32_t. A function that changes
// where the guest goes on (longjmp, the end of an exception) stores the address in ctx.pc and returns `Jump`.
//
//   o32      PlayStation, Nintendo 64, the PlayStation 2's I/O processor: 4 words in a0-a3 with room for them on the stack, 64-bit values in aligned pairs, floats of the
//            first two arguments in f12 and f14 while no integer came before
//   eabi32   PSP: 8 words in a0-a3, t0-t3, then the stack; 64-bit values in aligned pairs; floats in f12-f19 on their own
//   eabi64   the PlayStation 2's EE: 8 registers of 64 bits, then the stack in steps of 8; floats in f12-f19 on their own
#pragma once

#include "nue_legacy/mips/memory.hpp"
#include "nue_legacy/mips/rounding.hpp"

#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::mips {

enum class Abi : uint8_t { o32, eabi32, eabi64 };
struct Jump {};

// The address that call_guest gives as return address. No code is there: the call is over when ctx.pc gets it.
inline constexpr uint32_t kHostReturn = 0xFFFFFFF0u;

template <class Env> class Arguments {
public:
    using Context = typename Env::Context;
    using Memory = typename Env::Memory;
    Arguments(Context& ctx, uint8_t* base, unsigned first = 0) : ctx_(ctx), base_(base), word_(first) { if (first) floats_first_ = false; }

    template <class T> T next() {
        if constexpr (std::is_pointer_v<T>) {
            return guest_pointer<Memory, std::remove_pointer_t<T>>(base_, uint32_t(integer(false)));
        } else if constexpr (std::is_same_v<T, float> && has_float) {
            return next_float();
        } else {
            static_assert(sizeof(T) <= 8 && (std::is_arithmetic_v<T> || std::is_enum_v<T>), "a structure comes as a pointer: take one");
            if constexpr (std::is_same_v<T, double> && has_float && Env::abi == Abi::o32) if (floats_first_ && word_ < 4) return next_double();
            floats_first_ = false;
            const uint64_t raw = integer(sizeof(T) == 8);
            if constexpr (std::is_same_v<T, bool>) return raw != 0;
            else if constexpr (std::is_floating_point_v<T>) { T v; std::memcpy(&v, &raw, sizeof v); return v; }
            else return T(raw);
        }
    }

private:
    static constexpr bool has_float = requires(Context& c) { c.f[12]; };
    static constexpr unsigned registers = Env::abi == Abi::o32 ? 4 : 8;

    uint32_t stack(unsigned word) const {                     // `word` counts from the first argument that does not fit in registers (o32: from the first one of all)
        const uint32_t sp = lo32(ctx_.r[29]);
        return Env::abi == Abi::o32 ? sp + 4 * word : sp + 4 * (word - registers);
    }
    uint32_t word32(unsigned word) const { return word < registers ? lo32(ctx_.r[4 + word]) : load_memory<Memory, uint32_t>(base_, stack(word)); }
    uint64_t integer(bool wide) {
        if constexpr (Env::abi == Abi::eabi64) {
            const unsigned at = word_++;
            if (at < registers) return lo64(ctx_.r[4 + at]);
            return load_memory<Memory, uint64_t>(base_, lo32(ctx_.r[29]) + 8 * (at - registers));
        } else {
            if (!wide) return uint64_t(int64_t(int32_t(word32(word_++))));
            word_ = (word_ + 1) & ~1u;
            const uint64_t a = word32(word_), b = word32(word_ + 1);
            word_ += 2;
            return Memory::big_endian ? a << 32 | b : b << 32 | a;
        }
    }
    float next_float() {
        if constexpr (Env::abi == Abi::o32) {
            if (floats_first_ && word_ < 2) return ctx_.f[12 + 2 * word_++].f32;
            floats_first_ = false;
            const uint32_t raw = word32(word_++);
            float v;
            std::memcpy(&v, &raw, 4);
            return v;
        } else {
            if (floats_ < 8) return ctx_.f[12 + floats_++].f32;
            const uint32_t raw = uint32_t(integer(false));
            float v;
            std::memcpy(&v, &raw, 4);
            return v;
        }
    }
    double next_double() {                                    // o32 only
        word_ = (word_ + 1) & ~1u;
        const unsigned at = 12 + word_;                       // f12 or f14
        word_ += 2;
        if constexpr (requires { ctx_.f[0].f64; }) return ctx_.f[at].f64;
        else return 0;
    }

    Context& ctx_;
    uint8_t* base_;
    unsigned word_ = 0, floats_ = 0;
    bool floats_first_ = true;
};

template <class Env, class T> inline void set_result(typename Env::Context& ctx, T value) {
    if constexpr (std::is_same_v<T, float> && requires { ctx.f[0].f32; }) {
        ctx.f[0].f32 = value;
    } else if constexpr (std::is_same_v<T, double> && requires { ctx.f[0].f64; }) {
        ctx.f[0].f64 = value;
    } else if constexpr (sizeof(T) == 8) {
        uint64_t raw;
        std::memcpy(&raw, &value, 8);
        if constexpr (Env::abi == Abi::eabi64) { set64(ctx.r[2], raw); return; }
        set32(ctx.r[2], Env::Memory::big_endian ? uint32_t(raw >> 32) : uint32_t(raw));
        set32(ctx.r[3], Env::Memory::big_endian ? uint32_t(raw) : uint32_t(raw >> 32));
    } else {
        static_assert(sizeof(T) <= 4 && !std::is_pointer_v<T>, "return a guest address as a uint32_t");
        uint32_t raw = 0;
        if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) raw = uint32_t(value);
        else std::memcpy(&raw, &value, 4);
        set32(ctx.r[2], raw);
    }
}

template <class Env, class T> inline T result(const typename Env::Context& ctx) {
    if constexpr (std::is_same_v<T, float> && requires { ctx.f[0].f32; }) {
        return ctx.f[0].f32;
    } else if constexpr (std::is_same_v<T, double> && requires { ctx.f[0].f64; }) {
        return ctx.f[0].f64;
    } else {
        uint64_t raw;
        if constexpr (sizeof(T) < 8) raw = lo32(ctx.r[2]);
        else if constexpr (Env::abi == Abi::eabi64) raw = lo64(ctx.r[2]);
        else {
            const uint64_t v0 = lo32(ctx.r[2]), v1 = lo32(ctx.r[3]);
            raw = Env::Memory::big_endian ? v0 << 32 | v1 : v1 << 32 | v0;
        }
        T v;
        std::memcpy(&v, &raw, sizeof v);
        return v;
    }
}

// ---------------------------------------------------------------------------------------------------- host function -> guest function
namespace detail {
template <class Env, auto F> struct Thunk;
template <class Env, class R, class... A, R (*F)(A...)> struct Thunk<Env, F> {
    using Context = typename Env::Context;
    static void run(Context& ctx, uint8_t* base) {
        leave_guest(ctx);                                                        // the function runs in the host's rounding mode
        Arguments<Env> arguments(ctx, base);
        std::tuple<Hold<A>...> held{take<A>(ctx, arguments)...};                 // braces: the arguments are read in order
        std::apply([&](auto&... a) { finish(ctx, [&]() -> R { return F(give<A>(a)...); }); }, held);
        enter_guest(ctx);
    }
private:
    template <class T> static constexpr bool is_context = std::is_same_v<std::remove_cv_t<std::remove_reference_t<T>>, Context>;
    template <class T> using Hold = std::conditional_t<is_context<T>, Context*, std::remove_cv_t<std::remove_reference_t<T>>>;
    template <class T> static Hold<T> take(Context& ctx, Arguments<Env>& arguments) {
        if constexpr (is_context<T>) return &ctx;
        else return arguments.template next<std::remove_cv_t<std::remove_reference_t<T>>>();
    }
    template <class T> static decltype(auto) give(Hold<T>& held) {
        if constexpr (is_context<T>) return (*held);
        else return (held);
    }
    template <class Call> static void finish(Context& ctx, Call&& call) {
        const uint32_t back = lo32(ctx.r[31]);
        if constexpr (std::is_same_v<R, Jump>) { call(); return; }
        else if constexpr (std::is_void_v<R>) call();
        else set_result<Env, R>(ctx, call());
        ctx.pc = back;
    }
};
}  // namespace detail

// F as the guest calls it. Its address is a constant: tables of a library can be constexpr.
template <class Env, auto F> inline void guest_function(typename Env::Context& ctx, uint8_t* base) { detail::Thunk<Env, F>::run(ctx, base); }

// ---------------------------------------------------------------------------------------------------- host -> guest
namespace detail {
template <class Env> class Writer {
public:
    using Context = typename Env::Context;
    using Memory = typename Env::Memory;
    static constexpr unsigned registers = Env::abi == Abi::o32 ? 4 : 8;
    explicit Writer(Context& ctx) : ctx_(ctx) {}
    template <class T> void add(T value) {
        if constexpr (std::is_same_v<T, float> && requires { ctx_.f[0].f32; }) {
            if (Env::abi != Abi::o32 && floats_ < 8) { ctx_.f[12 + floats_++].f32 = value; return; }
            if (Env::abi == Abi::o32 && floats_first_ && words_ < 2) { ctx_.f[12 + 2 * words_].f32 = value; put32(value); return; }
        }
        static_assert(!std::is_pointer_v<T>, "pass a guest address as a uint32_t");
        floats_first_ = false;
        if constexpr (Env::abi == Abi::eabi64) {
            uint64_t raw = 0;
            if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) raw = sizeof(T) == 8 ? uint64_t(value) : uint64_t(int64_t(int32_t(uint32_t(value))));
            else std::memcpy(&raw, &value, sizeof value);
            slots_[words_++] = raw;
        } else if constexpr (sizeof(T) == 8) {
            uint64_t raw;
            std::memcpy(&raw, &value, 8);
            words_ = (words_ + 1) & ~1u;
            slots_[words_++] = Memory::big_endian ? raw >> 32 : raw & 0xFFFFFFFFu;
            slots_[words_++] = Memory::big_endian ? raw & 0xFFFFFFFFu : raw >> 32;
        } else {
            put32(value);
        }
    }
    // Fills the registers, and the stack below the present top. The caller puts the stack pointer back.
    void place(uint8_t* base) {
        const unsigned width = Env::abi == Abi::eabi64 ? 8 : 4;
        const unsigned on_stack = Env::abi == Abi::o32 ? (words_ > 4 ? words_ : 4) : (words_ > registers ? words_ - registers : 0);
        const uint32_t sp = (lo32(ctx_.r[29]) - on_stack * width) & ~15u;
        set32(ctx_.r[29], sp);
        for (unsigned i = 0; i < words_; ++i) {
            if (i < registers) {
                if (Env::abi == Abi::eabi64) set64(ctx_.r[4 + i], slots_[i]);
                else set32(ctx_.r[4 + i], uint32_t(slots_[i]));
            } else if (Env::abi == Abi::eabi64) {
                store_memory<Memory, uint64_t>(base, sp + 8 * (i - registers), slots_[i]);
            } else {
                store_memory<Memory, uint32_t>(base, sp + 4 * (Env::abi == Abi::o32 ? i : i - registers), uint32_t(slots_[i]));
            }
        }
    }
private:
    template <class T> void put32(T value) {
        uint32_t raw = 0;
        if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) raw = uint32_t(value);
        else std::memcpy(&raw, &value, 4);
        slots_[words_++] = raw;
    }
    Context& ctx_;
    uint64_t slots_[24] = {};
    unsigned words_ = 0, floats_ = 0;
    bool floats_first_ = true;
};
}  // namespace detail

// Calls the guest function at `target` and waits until it returns. The guest's stack is used below its present top; the stack pointer, ra and pc are put back. Registers that
// the convention lets a function destroy are not saved: a host function has already read its arguments when it calls.
template <class Env, class R = void, class... A>
inline R call_guest(typename Env::Context& ctx, uint8_t* base, uint32_t target, A... arguments) {
    static_assert(sizeof...(A) <= 12);
    const auto sp = ctx.r[29], ra = ctx.r[31];
    const uint32_t pc = ctx.pc;
    detail::Writer<Env> writer(ctx);
    (writer.add(arguments), ...);
    writer.place(base);
    set32(ctx.r[31], kHostReturn);
    ctx.pc = target;
    enter_guest(ctx);
    ctx.host->run(ctx, base, kHostReturn);
    leave_guest(ctx);
    ctx.r[29] = sp;
    ctx.r[31] = ra;
    ctx.pc = pc;
    if constexpr (!std::is_void_v<R>) return result<Env, R>(ctx);
}

}  // namespace nue::legacy::mips
