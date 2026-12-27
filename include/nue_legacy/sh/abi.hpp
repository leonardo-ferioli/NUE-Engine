// Between C++ functions of the host and the calling conventions of the family's compilers.
//
//   struct Env { using Memory = dreamcast::Memory; static constexpr Profile profile = Profile::sh4; static constexpr Convention convention = Convention::hitachi; };       in the console's header
//
//   Function* f = &guest_function<Env, &my_function>;                          goes in a FunctionTable
//   int r = call_guest<Env, int>(ctx, base, address, a, b);                    from a host function that received ctx, or from a machine that owns it
//
// my_function's parameters are read as the guest passed them. A first parameter `Context&` receives the processor and is no argument of the guest. `T*` is a guest pointer to plain memory, null when it was 0:
// the structures it points to are made of machine::be<T> / le<T>. A guest address that must stay a number is a uint32_t. A function that changes where the guest goes on (longjmp, the start of
// another program) stores the address in ctx.pc and returns `Jump`; so does one that has to wait: it leaves ctx.pc at its own address, and is called again after the next checkpoint.
//
//   hitachi   SHC, the compiler of most games: four words in r4-r7, then the stack; singles in fr4-fr11 in order, a hole left by the alignment of a double is used by the next single
//   gcc       KallistiOS, and the games that were made with GCC: the same, but on the little-endian SH-4 singles go in swapped pairs, the first in fr5, the second in fr4, and a hole is not used
//
// Without floating point registers (SH-2) floats travel as integers do. Structures travel by address. Research: cpu_sh.md section 4 (the Hitachi column is what GCC's own option for it reproduces).
#pragma once

#include "nue_legacy/sh/memory.hpp"
#include "nue_legacy/sh/rounding.hpp"

#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::sh {

enum class Convention : uint8_t { hitachi, gcc };
struct Jump {};

// The address that call_guest gives as return address. No code is there: the call is over when ctx.pc gets it.
inline constexpr uint32_t kHostReturn = 0xFFFFFFF0u;

namespace detail {

// Where the next argument goes: the same walk for reading and for writing.
template <class Env> class Places {
public:
    static constexpr bool floats = Env::profile == Profile::sh4;
    // Words: r4 + n while n < 4, then the stack at 4 * (n - 4). 64 bits take two in a row; when only one register is left they go on the stack whole.
    unsigned word() { return words_ < 4 ? words_++ : 4 + stack_++; }
    unsigned word_pair() { if (words_ <= 2) { const unsigned at = words_; words_ += 2; return at; } words_ = 4; const unsigned at = 4 + stack_; stack_ += 2; return at; }
    // Floating point registers by number, or -1: on the stack, one or two words.
    int single() {
        if constexpr (Env::convention == Convention::hitachi) {
            for (unsigned n = 4; n < 12; ++n) if (!(used_ >> n & 1)) { used_ |= 1u << n; return int(n); }
            return -1;
        } else {
            if (next_ >= 12) return -1;
            const unsigned n = next_++;
            return int(Env::Memory::big_endian ? n : n ^ 1);
        }
    }
    int pair() {
        if constexpr (Env::convention == Convention::hitachi) {
            for (unsigned n = 4; n < 12; n += 2) if (!(used_ >> n & 3)) { used_ |= 3u << n; return int(n); }
            return -1;
        } else {
            next_ = (next_ + 1) & ~1u;
            if (next_ >= 12) return -1;
            const unsigned n = next_;
            next_ += 2;
            return int(n);
        }
    }
    unsigned stack(unsigned count) { const unsigned at = 4 + stack_; stack_ += count; return at; }
    unsigned stack_words() const { return stack_; }
private:
    unsigned words_ = 0, stack_ = 0, used_ = 0, next_ = 4;
};

template <class T> inline uint32_t bits32(T v) {
    if constexpr (std::is_floating_point_v<T>) { uint32_t raw; static_assert(sizeof(T) == 4); std::memcpy(&raw, &v, 4); return raw; }
    else return uint32_t(int32_t(v));                                             // extended with its sign, as a compiler does
}
template <class T> inline uint64_t bits64(T v) { uint64_t raw; static_assert(sizeof(T) == 8); std::memcpy(&raw, &v, 8); return raw; }
template <class T> inline T from_bits(uint64_t raw) {
    if constexpr (std::is_same_v<T, bool>) return raw != 0;
    else if constexpr (std::is_floating_point_v<T>) { T v; std::memcpy(&v, &raw, sizeof v); return v; }
    else return T(raw);
}

}  // namespace detail

template <class Env> class Arguments {
public:
    using Memory = typename Env::Memory;
    Arguments(Context& ctx, uint8_t* base) : ctx_(ctx), base_(base) {}

    template <class T> T next() {
        if constexpr (std::is_pointer_v<T>) {
            return guest_pointer<Memory, std::remove_pointer_t<T>>(base_, word(places_.word()));
        } else if constexpr (std::is_same_v<T, float> && detail::Places<Env>::floats) {
            const int n = places_.single();
            return detail::from_bits<float>(n >= 0 ? ctx_.fr[n] : word(places_.stack(1)));
        } else if constexpr (std::is_same_v<T, double> && detail::Places<Env>::floats) {
            const int n = places_.pair();
            if (n >= 0) return detail::from_bits<double>(uint64_t(ctx_.fr[n]) << 32 | ctx_.fr[n + 1]);
            return detail::from_bits<double>(two(places_.stack(2)));
        } else {
            static_assert(sizeof(T) <= 8 && (std::is_arithmetic_v<T> || std::is_enum_v<T>), "a structure comes as a pointer: take one");
            if constexpr (sizeof(T) == 8) return detail::from_bits<T>(two(places_.word_pair()));
            else return detail::from_bits<T>(word(places_.word()));
        }
    }

private:
    uint32_t word(unsigned at) const { return at < 4 ? ctx_.r[4 + at] : load<Memory, uint32_t>(ctx_, base_, ctx_.r[15] + 4 * (at - 4)); }
    uint64_t two(unsigned at) const {
        const uint64_t a = word(at), b = word(at + 1);
        return Memory::big_endian ? a << 32 | b : b << 32 | a;
    }
    Context& ctx_;
    uint8_t* base_;
    detail::Places<Env> places_;
};

template <class Env, class T> inline void set_result(Context& ctx, T value) {
    if constexpr (std::is_same_v<T, float> && detail::Places<Env>::floats) {
        ctx.fr[0] = detail::bits32(value);
    } else if constexpr (sizeof(T) == 8) {
        const uint64_t raw = detail::bits64(value);
        const uint32_t high = uint32_t(raw >> 32), low = uint32_t(raw);
        if constexpr (std::is_same_v<T, double> && detail::Places<Env>::floats) { ctx.fr[0] = high; ctx.fr[1] = low; }
        else { ctx.r[0] = Env::Memory::big_endian ? high : low; ctx.r[1] = Env::Memory::big_endian ? low : high; }
    } else {
        static_assert(sizeof(T) <= 4 && !std::is_pointer_v<T>, "return a guest address as a uint32_t");
        ctx.r[0] = detail::bits32(value);
    }
}

template <class Env, class T> inline T result(const Context& ctx) {
    if constexpr (std::is_same_v<T, float> && detail::Places<Env>::floats) return detail::from_bits<float>(ctx.fr[0]);
    else if constexpr (std::is_same_v<T, double> && detail::Places<Env>::floats) return detail::from_bits<double>(uint64_t(ctx.fr[0]) << 32 | ctx.fr[1]);
    else if constexpr (sizeof(T) == 8) return detail::from_bits<T>(Env::Memory::big_endian ? uint64_t(ctx.r[0]) << 32 | ctx.r[1] : uint64_t(ctx.r[1]) << 32 | ctx.r[0]);
    else return detail::from_bits<T>(ctx.r[0]);
}

// ---------------------------------------------------------------------------------------------------- the guest calls the host
namespace detail {
template <class Env, auto F> struct Thunk;
template <class Env, class R, class... A, R (*F)(A...)> struct Thunk<Env, F> {
    static void run(Context& ctx, uint8_t* base) {
        leave_guest(ctx);                                                        // the function runs in the host's floating point mode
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
        const uint32_t back = ctx.pr;
        if constexpr (std::is_same_v<R, Jump>) { call(); return; }
        else if constexpr (std::is_void_v<R>) call();
        else set_result<Env, R>(ctx, call());
        ctx.pc = back;
    }
};
}  // namespace detail

// F as the guest calls it. Its address is a constant: tables of services can be constexpr.
template <class Env, auto F> inline void guest_function(Context& ctx, uint8_t* base) { detail::Thunk<Env, F>::run(ctx, base); }

// ---------------------------------------------------------------------------------------------------- the host calls the guest
namespace detail {
template <class Env> class Writer {
public:
    using Memory = typename Env::Memory;
    explicit Writer(Context& ctx) : ctx_(ctx) {}
    template <class T> void add(T value) {
        static_assert(!std::is_pointer_v<T>, "pass a guest address as a uint32_t");
        if constexpr (std::is_same_v<T, float> && Places<Env>::floats) {
            const int n = places_.single();
            if (n >= 0) ctx_.fr[n] = bits32(value);
            else put(places_.stack(1), bits32(value));
        } else if constexpr (std::is_same_v<T, double> && Places<Env>::floats) {
            const int n = places_.pair();
            const uint64_t raw = bits64(value);
            if (n >= 0) { ctx_.fr[n] = uint32_t(raw >> 32); ctx_.fr[n + 1] = uint32_t(raw); }
            else put_two(places_.stack(2), raw);
        } else if constexpr (sizeof(T) == 8) {
            put_two(places_.word_pair(), bits64(value));
        } else {
            put(places_.word(), bits32(value));
        }
    }
    // Puts what did not fit in registers on the stack, below its present top. The caller puts the stack pointer back.
    void place(uint8_t* base) {
        const unsigned count = places_.stack_words();
        ctx_.r[15] -= 4 * count;
        for (unsigned i = 0; i < count; ++i) store<Memory, uint32_t>(ctx_, base, ctx_.r[15] + 4 * i, stack_[i]);
    }
private:
    void put(unsigned at, uint32_t v) { if (at < 4) ctx_.r[4 + at] = v; else stack_[at - 4] = v; }
    void put_two(unsigned at, uint64_t v) {
        put(at, uint32_t(Memory::big_endian ? v >> 32 : v));
        put(at + 1, uint32_t(Memory::big_endian ? v : v >> 32));
    }
    Context& ctx_;
    Places<Env> places_;
    uint32_t stack_[24] = {};
};
}  // namespace detail

// Calls the guest function at `target` and waits until it returns. The guest's stack is used below its present top; the stack pointer, pr and pc are put back. Registers that the convention lets a function
// destroy are not saved: a host function has already read its arguments when it calls. The processor cannot be parked while this waits, so on the Saturn it holds the other one up: for short functions.
template <class Env, class R = void, class... A> inline R call_guest(Context& ctx, uint8_t* base, uint32_t target, A... arguments) {
    static_assert(sizeof...(A) <= 12);
    const uint32_t sp = ctx.r[15], pr = ctx.pr, pc = ctx.pc;
    detail::Writer<Env> writer(ctx);
    (writer.add(arguments), ...);
    writer.place(base);
    ctx.pr = kHostReturn;
    ctx.pc = target;
    ++ctx.nesting;
    enter_guest(ctx);
    ctx.host->run(ctx, base, kHostReturn);
    leave_guest(ctx);
    --ctx.nesting;
    ctx.r[15] = sp;
    ctx.pr = pr;
    ctx.pc = pc;
    if constexpr (!std::is_void_v<R>) return result<Env, R>(ctx);
}

}  // namespace nue::legacy::sh
