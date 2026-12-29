// The procedure call standard of 64-bit ARM (AAPCS64) between the guest and host functions.
//
//   int32_t Read(FileHandle* file, int64_t offset, void* to, size_t bytes);
//   code.set(address, a64_host<&Read>);                                     // the guest can call it: arguments and result come from the signature
//   code.set(address, a64_host<&FileHandle::Close>);                        // a member function: the guest's `this` is the first argument
//   int32_t Print(A64Context& c, const char* format, A64VarArgs more);      // A64Context& gets the context and is no argument; A64VarArgs, the last one, is `...`
//   int32_t r = a64_call<int32_t>(c, callback, user, 3, 1.5f);              // the host calls the guest
//
// What passes, in both directions:
//   integers, enumerations, pointers, bool   general registers. A narrow one is cut to its size where it arrives: the rest of the register means nothing
//   float, double                            vector registers; unsigned __int128 too: it stands for a vector of 128 bits (float32x4_t and the like)
//   __int128                                 two general registers, the first one even
//   a structure of 1 to 4 equal floats,      a vector register for each member, whatever the size. An aggregate is recognised; of a class with constructors or a union
//     doubles or vectors, and only those     inside, a64_floats<T> has to tell
//   another one of up to 16 bytes            general registers
//   a larger one                             the address of a copy, which the caller makes. A host function takes it as `const T&` or by value
//   a class with a copy constructor or       always an address: `const T&`, `T&`
//     destructor of its own
// What finds no register left goes on the stack. A result travels like a first argument, but a larger structure is written where x8 points.
//
// A64Resume and A64ThreadEnd go through host functions as C++ exceptions, so one that calls the guest cannot be noexcept, and keeps what it has to give back in objects.
#pragma once
#include "nue_legacy/arm/a64/run.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::arm {

// Specialize for a class whose members are 1 to 4 equal floating-point numbers where the compiler cannot see it, or where it sees wrong:
//   template <> struct a64_floats<Vec3> { using type = float; static constexpr uint32_t count = 3; };                  // count 0: it is none
template <class T> struct a64_floats;
// Specialize for a structure that has `alignas(16)` itself while its members need less: the standard counts the members only, so it is 8 there.
template <class T> inline constexpr uint32_t a64_alignment = alignof(T) >= 16 ? 16 : 8;

// The host's floating-point mode while a host function runs, and the guest's again after it. a64_host does it for every function.
class A64HostMode {
public:
    explicit A64HostMode(const A64Context& c) : c_(c) { if (const uint64_t host = a64_mode::host(c); host != a64_mode::guest(c)) a64_mode::set(host); }
    ~A64HostMode() { if (const uint64_t guest = a64_mode::guest(c_); a64_mode::now() != guest) a64_mode::set(guest); }      // also what the function changed and left so
    A64HostMode(const A64HostMode&) = delete;
    A64HostMode& operator=(const A64HostMode&) = delete;
private:
    const A64Context& c_;
};

// A pointer to a member function as the guest's compiler keeps it: 16 bytes, passed by value. With the low bit of `adjust` set, `function` is a place in the table of
// virtual functions. a64_call_member goes there.
struct A64Member { uint64_t function; int64_t adjust; };
// The guest's va_list. As an argument it is a pointer: A64VaList*.
struct A64VaList { uint64_t stack, general_top, vector_top; int32_t general, vector; };        // the last two: from -64 and -128 up to 0, then the stack
static_assert(sizeof(A64Member) == 16 && sizeof(A64VaList) == 32);

class A64VarArgs;

namespace a64_abi {

using Vector = unsigned __int128;
using Wide = __int128;

template <class T> inline constexpr bool kGeneral = (std::is_integral_v<T> && sizeof(T) <= 8) || std::is_enum_v<T> || std::is_pointer_v<T> || std::is_null_pointer_v<T>;
template <class T> inline constexpr bool kFloating = std::is_same_v<T, float> || std::is_same_v<T, double> || std::is_same_v<T, Vector>;

// ---- structures of equal floating-point members
template <class F> struct Only { template <class T> requires(std::same_as<T, F>) operator T() const; };        // becomes an F and nothing else
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-braces"
template <class T, class F, class I> inline constexpr bool kOfThese = false;
template <class T, class F, size_t... I> inline constexpr bool kOfThese<T, F, std::index_sequence<I...>> = requires { T{(void(I), Only<F>{})...}; };
#pragma clang diagnostic pop
template <class T, class F> consteval uint32_t count_of() {
    if constexpr (std::is_aggregate_v<T> && !std::is_array_v<T> && sizeof(T) % sizeof(F) == 0 && sizeof(T) <= 4 * sizeof(F))
        return kOfThese<T, F, std::make_index_sequence<sizeof(T) / sizeof(F)>> ? uint32_t(sizeof(T) / sizeof(F)) : 0;
    else return 0;
}
// A union that has floating-point numbers in front and may have others, or a class that hides its members.
template <class T> consteval bool unclear() {
    using One = std::make_index_sequence<1>;
    if constexpr (std::is_union_v<T>) return kOfThese<T, float, One> || kOfThese<T, double, One> || kOfThese<T, Vector, One>;
    else return std::is_class_v<T> && !std::is_aggregate_v<T> && sizeof(T) % 4 == 0 && alignof(T) >= 4 && sizeof(T) <= 64;
}
struct Members { uint32_t count, bytes; };
template <class T> consteval Members members() {
    if constexpr (std::is_class_v<T>) {                                                 // a union has to tell itself
        if (const uint32_t n = count_of<T, float>()) return {n, 4};
        if (const uint32_t n = count_of<T, double>()) return {n, 8};
        if (const uint32_t n = count_of<T, Vector>()) return {n, 16};
    }
    return {0, 0};
}
template <uint32_t bytes> struct Float { using type = void; };
template <> struct Float<4> { using type = float; };
template <> struct Float<8> { using type = double; };
template <> struct Float<16> { using type = Vector; };

}  // namespace a64_abi

template <class T> struct a64_floats {
    using type = typename a64_abi::Float<a64_abi::members<T>().bytes>::type;
    static constexpr uint32_t count = a64_abi::members<T>().count;
    static constexpr bool unclear = a64_abi::unclear<T>();                              // only here: a specialization has made it clear
};

namespace a64_abi {

template <class T> concept Unclear = requires { requires a64_floats<T>::unclear; };

// ---- the way of a type
enum class Way { General, Floating, Floats, Small, Memory };

// What C++ calls trivial for the purposes of calls: such a class may travel in registers.
template <class T> inline constexpr bool kTrivial = std::is_trivially_destructible_v<T> && (std::is_copy_constructible_v<T> || std::is_move_constructible_v<T>) &&
                                                    (!std::is_copy_constructible_v<T> || std::is_trivially_copy_constructible_v<T>) &&
                                                    (!std::is_move_constructible_v<T> || std::is_trivially_move_constructible_v<T>);
template <class T> consteval Way way() {
    static_assert(!std::is_same_v<T, long double>, "128 bits on the guest, something else here: take unsigned __int128, and convert it");
    static_assert(!std::is_same_v<T, wchar_t>, "4 bytes on the guest, 2 on Windows: take char32_t");
    static_assert(sizeof(long) == 8 || (!std::is_same_v<T, long> && !std::is_same_v<T, unsigned long>), "8 bytes on the guest, 4 on Windows: take int64_t or uint64_t");
    static_assert(!std::is_pointer_v<T> || !std::is_function_v<std::remove_pointer_t<T>>, "an address in the guest cannot be called as a host function: take uint64_t, and a64_call it");
    static_assert(!std::is_member_pointer_v<T>, "the guest's pointers to members look different: take A64Member, or int64_t for a data member");
    static_assert(!std::is_array_v<T>, "an array is not passed: a pointer is");
    if constexpr (kGeneral<T>) return Way::General;
    else if constexpr (kFloating<T>) return Way::Floating;
    else if constexpr (std::is_same_v<T, Wide>) return Way::Small;
    else if constexpr (!kTrivial<T>) return Way::Memory;
    else {
        static_assert(!Unclear<T>, "specialize a64_floats for this type: whether its members are equal floating-point numbers decides how it is passed, and that cannot be seen from here");
        if constexpr (a64_floats<T>::count != 0) {
            static_assert(a64_floats<T>::count <= 4 && sizeof(T) == a64_floats<T>::count * sizeof(typename a64_floats<T>::type));
            return Way::Floats;
        } else return sizeof(T) <= 16 ? Way::Small : Way::Memory;
    }
}
template <class T> inline constexpr Way kWay = way<T>();
template <class T> using FloatOf = typename a64_floats<T>::type;

// ---- where the next argument is
struct Slot { enum Where { General, Vector, Stack } where; uint32_t index; uint64_t offset; };          // the first of its registers, or how far above sp
struct Position {
    uint32_t general = 0, vector = 0;
    uint64_t stack = 0;

    constexpr Slot on_stack(uint64_t bytes, uint64_t align) {
        stack = (stack + align - 1) & ~(align - 1);
        const uint64_t at = stack;
        stack += (bytes + 7) & ~uint64_t(7);
        return {Slot::Stack, 0, at};
    }
    // All of it in registers or all of it on the stack; and once one went on the stack, no later one goes back into registers of that kind.
    constexpr Slot in_registers(Slot::Where where, uint32_t& used, uint32_t count, uint64_t bytes, uint64_t align) {
        if (used + count <= 8) { used += count; return {where, used - count, 0}; }
        used = 8;
        return on_stack(bytes, align);
    }
    template <class T> constexpr Slot take() {
        constexpr Way w = kWay<T>;
        if constexpr (w == Way::General || w == Way::Memory) return in_registers(Slot::General, general, 1, 8, 8);
        else if constexpr (w == Way::Floating) return in_registers(Slot::Vector, vector, 1, sizeof(T), std::max<uint64_t>(alignof(T), 8));
        else if constexpr (w == Way::Floats) return in_registers(Slot::Vector, vector, a64_floats<T>::count, sizeof(T), std::max<uint64_t>(alignof(FloatOf<T>), 8));
        else {
            if constexpr (a64_alignment<T> == 16) general = (general + 1) & ~1u;
            return in_registers(Slot::General, general, uint32_t(sizeof(T) + 7) / 8, sizeof(T), a64_alignment<T>);
        }
    }
};

// ---- values from and to registers
template <class T> T from_general(uint64_t v) {
    if constexpr (std::is_same_v<T, bool>) return (v & 0xFF) != 0;
    else if constexpr (std::is_null_pointer_v<T>) return nullptr;
    else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(uintptr_t(v));
    else if constexpr (std::is_enum_v<T>) return static_cast<T>(from_general<std::underlying_type_t<T>>(v));
    else return static_cast<T>(v);
}
template <class T> uint64_t to_general(T v) {
    if constexpr (std::is_pointer_v<T>) return uint64_t(reinterpret_cast<uintptr_t>(v));
    else if constexpr (std::is_null_pointer_v<T>) return 0;
    else if constexpr (std::is_enum_v<T>) return uint64_t(static_cast<std::underlying_type_t<T>>(v));
    else return uint64_t(v);                                                            // of a negative int, all 64 bits: also right where the guest takes an int64_t
}
inline const void* host_pointer(uint64_t address) { return reinterpret_cast<const void*>(uintptr_t(address)); }
inline void* host_pointer_to(uint64_t address) { return reinterpret_cast<void*>(uintptr_t(address)); }

// A T whose bytes `fill` writes. It needs no default constructor.
template <class T, class Fill> T made(const Fill& fill) {
    alignas(T) std::byte bytes[sizeof(T)];
    fill(bytes);
    return static_cast<T&&>(*std::launder(reinterpret_cast<T*>(bytes)));
}
template <class T> T load(uint64_t address) { return made<T>([&](std::byte* to) { std::memcpy(to, host_pointer(address), sizeof(T)); }); }

// Registers and stack pointer at a call: those of a context, or a copy.
struct Registers { const uint64_t* x; const Vector* v; uint64_t sp; };
inline Registers registers(const A64Context& c) { return {c.x, c.v, c.x[31]}; }

// The T that lies at a slot. Of a structure in memory the slot has the address.
template <class T> T read(const Registers& r, const Slot& s) {
    constexpr Way w = kWay<T>;
    if constexpr (w == Way::General) return from_general<T>(s.where == Slot::General ? r.x[s.index] : load<uint64_t>(r.sp + s.offset));
    else if constexpr (w == Way::Memory) {
        static_assert(kTrivial<T>, "a class with its own copy constructor or destructor is passed as an address: take const T&");
        return load<T>(s.where == Slot::General ? r.x[s.index] : load<uint64_t>(r.sp + s.offset));
    } else return made<T>([&](std::byte* to) {
        if (s.where == Slot::Stack) std::memcpy(to, host_pointer(r.sp + s.offset), sizeof(T));
        else if constexpr (w == Way::Floating) std::memcpy(to, &r.v[s.index], sizeof(T));
        else if constexpr (w == Way::Floats) for (uint32_t i = 0; i < a64_floats<T>::count; ++i) std::memcpy(to + i * sizeof(FloatOf<T>), &r.v[s.index + i], sizeof(FloatOf<T>));
        else std::memcpy(to, &r.x[s.index], sizeof(T));
    });
}
// `value` into its slot; `stack` is where the stack begins, `copy` a place for a structure that travels by address.
template <class T> void write(A64Context& c, const Slot& s, uint64_t stack, uint64_t copy, const T& value) {
    constexpr Way w = kWay<T>;
    const void* const from = std::addressof(value);
    if constexpr (w == Way::General || w == Way::Memory) {
        uint64_t word;
        if constexpr (w == Way::General) word = to_general(value);
        else {
            static_assert(kTrivial<T>, "a class with its own copy constructor or destructor is passed as an address: give a pointer to it");
            std::memcpy(host_pointer_to(word = copy), from, sizeof(T));
        }
        if (s.where == Slot::General) c.x[s.index] = word;
        else std::memcpy(host_pointer_to(stack + s.offset), &word, 8);
    } else if (s.where == Slot::Stack) std::memcpy(host_pointer_to(stack + s.offset), from, sizeof(T));
    else if constexpr (w == Way::Small) std::memcpy(&c.x[s.index], from, sizeof(T));
    else {
        constexpr uint32_t count = w == Way::Floats ? a64_floats<T>::count : 1, bytes = uint32_t(sizeof(T)) / count;
        for (uint32_t i = 0; i < count; ++i) { c.v[s.index + i] = 0; std::memcpy(&c.v[s.index + i], static_cast<const char*>(from) + i * bytes, bytes); }
    }
}

// ---- the guest calls the host
template <class T> decltype(auto) argument(A64Context& c, Position& p) {
    using V = std::remove_cv_t<T>;
    if constexpr (std::is_same_v<T, A64Context&> || std::is_same_v<T, const A64Context&>) return static_cast<T>(c);
    else if constexpr (std::is_same_v<V, A64VarArgs>) return V(registers(c), p);
    else if constexpr (std::is_reference_v<T>) return static_cast<T>(*read<std::remove_reference_t<T>*>(registers(c), p.take<std::remove_reference_t<T>*>()));     // it is an address
    else return read<V>(registers(c), p.take<V>());
}
template <class T, class... Rest> consteval bool only_last_varies() {
    if constexpr (sizeof...(Rest) == 0) return true;
    else return !std::is_same_v<std::remove_cvref_t<T>, A64VarArgs> && only_last_varies<Rest...>();
}
// The order matters: the host's mode, the arguments, the function, its result, the guest's mode.
template <class R, class... A, class F> void run(A64Context& c, const F& f) {
    if constexpr (sizeof...(A) != 0) static_assert(only_last_varies<A...>(), "A64VarArgs stands for `...`: it is the last one");
    const uint64_t memory = c.x[8];
    const A64HostMode mode(c);
    [[maybe_unused]] Position p;
    std::tuple<decltype(argument<A>(c, p))...> values{argument<A>(c, p)...};                                                     // braces: from the first to the last
    const auto call = [&]() -> R { return std::apply([&](auto&... v) -> R { return f(static_cast<A&&>(v)...); }, values); };
    if constexpr (std::is_void_v<R>) call();
    else if constexpr (std::is_reference_v<R>) c.x[0] = to_general(std::addressof(call()));
    else if constexpr (kWay<std::remove_cv_t<R>> == Way::Memory) ::new (host_pointer_to(memory)) std::remove_cv_t<R>(call());
    else { const R result = call(); Position first; write<std::remove_cv_t<R>>(c, first.take<std::remove_cv_t<R>>(), 0, 0, result); }
}
template <class R, class... A> void invoke(A64Context& c, R (*f)(A...)) { run<R, A...>(c, f); }
template <class R, class C, class... A> void invoke(A64Context& c, R (C::*f)(A...)) {
    run<R, C*, A...>(c, [f](C* self, A... a) -> R { return (self->*f)(static_cast<A&&>(a)...); });
}
template <class R, class C, class... A> void invoke(A64Context& c, R (C::*f)(A...) const) {
    run<R, const C*, A...>(c, [f](const C* self, A... a) -> R { return (self->*f)(static_cast<A&&>(a)...); });
}

// ---- the host calls the guest
template <class... A> consteval uint64_t stack_bytes() { [[maybe_unused]] Position p; ((void)p.take<A>(), ...); return (p.stack + 15) & ~uint64_t(15); }
template <class T> consteval uint64_t copy_bytes() { return kWay<T> == Way::Memory ? (sizeof(T) + 15) & ~uint64_t(15) : 0; }

}  // namespace a64_abi

// The host function F as a function of the guest.
template <auto F> void a64_host(A64Context& c) { a64_abi::invoke(c, F); }

// Calls the guest from a host function, on the guest's own stack below what is there. Arguments are taken as they are written: 3 is an int, 1.5f a float. A result may be
// any type of the list above, a reference, or void.
template <class R = void, class... A> R a64_call(A64Context& c, uint64_t function, A... arguments) {
    using namespace a64_abi;
    using Plain = std::remove_cv_t<R>;
    constexpr bool in_memory = [] { if constexpr (std::is_void_v<R> || std::is_reference_v<R>) return false; else return kWay<Plain> == Way::Memory; }();
    const uint64_t sp = c.x[31];
    uint64_t room = sp & ~uint64_t(15);
    [[maybe_unused]] uint64_t result = 0;
    if constexpr (in_memory) result = room = (room - sizeof(Plain)) & ~uint64_t(std::max<size_t>(alignof(Plain), 16) - 1);
    const uint64_t copies = room - (copy_bytes<A>() + ... + 0), stack = copies - stack_bytes<A...>();
    c.x[31] = stack;
    [[maybe_unused]] Position p;
    [[maybe_unused]] uint64_t copy = copies;
    ((write<A>(c, p.take<A>(), stack, copy, arguments), copy += copy_bytes<A>()), ...);
    if constexpr (in_memory) c.x[8] = result;
    a64_enter(c, function);
    c.x[31] = sp;
    if constexpr (std::is_reference_v<R>) return static_cast<R>(*from_general<std::remove_reference_t<R>*>(c.x[0]));
    else if constexpr (in_memory) {
        struct Made { Plain* it; ~Made() { it->~Plain(); } } made{std::launder(static_cast<Plain*>(host_pointer_to(result)))};
        return static_cast<Plain&&>(*made.it);
    } else if constexpr (!std::is_void_v<R>) { Position first; return a64_abi::read<Plain>(registers(c), first.take<Plain>()); }
}

// The function that the guest's `(object->*member)(...)` calls.
template <class R = void, class... A> R a64_call_member(A64Context& c, const A64Member& member, const void* object, A... arguments) {
    const uint64_t self = uint64_t(reinterpret_cast<uintptr_t>(object)) + uint64_t(member.adjust >> 1);
    const uint64_t function = member.adjust & 1 ? a64_abi::load<uint64_t>(a64_abi::load<uint64_t>(self) + member.function) : member.function;
    return a64_call<R>(c, function, self, arguments...);
}
// `object->f(...)`, where f is the virtual function number `index` of its table, counted from 0. A virtual destructor takes two of them.
template <class R = void, class... A> R a64_call_virtual(A64Context& c, const void* object, uint32_t index, A... arguments) {
    return a64_call_member<R>(c, A64Member{uint64_t(index) * 8, 1}, object, arguments...);
}

// The arguments of `...`, one after the other. As the last parameter of a host function it begins behind the named ones. It keeps the registers of the call, so the
// function may call the guest between two of them.
class A64VarArgs {
public:
    A64VarArgs(const a64_abi::Registers& r, const a64_abi::Position& p) : p_(p), sp_(r.sp) { std::memcpy(x_, r.x, sizeof x_); std::memcpy(v_, r.v, sizeof v_); }
    explicit A64VarArgs(const A64Context& c, uint32_t named_general, uint32_t named_vector = 0) : A64VarArgs(a64_abi::registers(c), {named_general, named_vector}) {}
    // Those of a va_list that the guest gives, which moves on as the guest's own va_arg would move it.
    explicit A64VarArgs(A64VaList* list) : list_(list) {}
    explicit A64VarArgs(uint64_t address_of_list) : list_(static_cast<A64VaList*>(a64_abi::host_pointer_to(address_of_list))) {}

    template <class T> T next() {
        static_assert(!std::is_same_v<T, float>, "a float is a double here");
        if (!list_) return a64_abi::read<T>({x_, v_, sp_}, p_.take<T>());
        return from_list<T>();
    }
private:
    template <class T> T from_list() {
        using namespace a64_abi;
        constexpr Way w = kWay<T>;
        if constexpr (w == Way::Memory) return load<T>(from_list<uint64_t>());
        else {
            constexpr bool vector = w == Way::Floating || w == Way::Floats;
            constexpr uint32_t members = w == Way::Floats ? a64_floats<T>::count : 1;
            constexpr uint32_t align = w == Way::Small ? a64_alignment<T> : sizeof(T) / members == 16 ? 16 : 8;
            A64VaList l;
            std::memcpy(&l, list_, sizeof l);
            int32_t& offset = vector ? l.vector : l.general;
            if (offset < 0) {
                if (!vector && align == 16) offset = (offset + 15) & ~15;
                const int32_t at = offset;
                offset += vector ? int32_t(members * 16) : int32_t((sizeof(T) + 7) & ~size_t(7));                  // it stays there when the argument did not fit
                if (offset <= 0) {
                    std::memcpy(list_, &l, sizeof l);
                    const uint64_t from = (vector ? l.vector_top : l.general_top) + uint64_t(int64_t(at));
                    if constexpr (w == Way::General) return from_general<T>(load<uint64_t>(from));
                    else if constexpr (w == Way::Small) return load<T>(from);
                    else return made<T>([&](std::byte* to) { for (uint32_t i = 0; i < members; ++i) std::memcpy(to + i * (sizeof(T) / members), host_pointer(from + i * 16), sizeof(T) / members); });
                }
            }
            const uint64_t from = (l.stack + align - 1) & ~uint64_t(align - 1);
            l.stack = from + ((sizeof(T) + 7) & ~size_t(7));
            std::memcpy(list_, &l, sizeof l);
            if constexpr (w == Way::General) return from_general<T>(load<uint64_t>(from));
            else return load<T>(from);
        }
    }
    uint64_t x_[8] = {};
    unsigned __int128 v_[8] = {};
    a64_abi::Position p_;
    uint64_t sp_ = 0;
    A64VaList* list_ = nullptr;                                                         // of the guest's memory: may stand at any place
};

}  // namespace nue::legacy::arm
