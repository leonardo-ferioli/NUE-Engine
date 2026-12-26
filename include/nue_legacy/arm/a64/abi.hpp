// The procedure call standard of 64-bit ARM (AAPCS64) between the guest and host functions.
//
//   int32_t Read(FileHandle* file, int64_t offset, void* to, size_t bytes);
//   code.set(address, a64_host<&Read>);                                     // the guest can call it: arguments and result come from the signature
//   int32_t r = a64_call<int32_t>(c, callback, user, 3, 1.5f);              // the host calls the guest
//   int32_t Print(A64Context& c, const char* format);                       // a first parameter A64Context& gets the context, and is no argument
//   A64VarArgs more(c, 1); int32_t n = more.next<int32_t>();                // `...` after one named general argument
//
// Which types pass: integers, enumerations, pointers, bool, float, double, unsigned __int128 as a vector; trivially copyable structures of up to 16 bytes, by value in
// general registers, or in vector registers when a64_floats<T> says that they are one to four equal floats or doubles; larger ones as the pointer the standard makes of
// them, which a host function takes as `const T&`. A larger result is written where x8 points. A class with its own copy constructor or destructor is always a pointer.
#pragma once
#include "nue_legacy/arm/a64/run.hpp"

#include <cstring>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nue::legacy::arm {

// Specialize for structures of 1 to 4 equal floating-point members: template <> struct a64_floats<Vec3> { using type = float; static constexpr uint32_t count = 3; };
template <class T> struct a64_floats { using type = void; static constexpr uint32_t count = 0; };

// The host's floating-point mode while a host function runs, and the guest's again after it.
class A64HostMode {
public:
    explicit A64HostMode(A64Context& c);
    ~A64HostMode();
    A64HostMode(const A64HostMode&) = delete;
    A64HostMode& operator=(const A64HostMode&) = delete;
private:
    A64Context& c_;
    uint64_t control_;
};

namespace a64_abi {

template <class T> inline constexpr bool kGeneral = std::is_integral_v<T> || std::is_enum_v<T> || std::is_pointer_v<T> || std::is_null_pointer_v<T>;
template <class T> inline constexpr bool kFloating = std::is_same_v<T, float> || std::is_same_v<T, double>;

template <class T> T from_general(uint64_t v) {
    if constexpr (std::is_same_v<T, bool>) return (v & 0xFF) != 0;                      // the rest of the register means nothing
    else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(uintptr_t(v));
    else return static_cast<T>(v);
}
template <class T> uint64_t to_general(T v) {
    if constexpr (std::is_pointer_v<T>) return uint64_t(reinterpret_cast<uintptr_t>(v));
    else if constexpr (std::is_null_pointer_v<T>) return 0;
    else if constexpr (std::is_enum_v<T>) return uint64_t(static_cast<std::underlying_type_t<T>>(v));
    else return uint64_t(v);
}

struct Position {
    uint32_t general = 0, vector = 0;
    uint64_t stack = 0;
    uint64_t take_stack(uint64_t bytes, uint64_t align) {
        stack = (stack + align - 1) & ~(align - 1);
        const uint64_t at = stack;
        stack += (bytes + 7) & ~uint64_t(7);
        return at;
    }
};

template <class T> T read_argument(const A64Context& c, Position& p) {
    const uint64_t sp = c.x[31];
    const auto from_stack = [&]<class V>(V& v, uint64_t align) { std::memcpy(&v, reinterpret_cast<const void*>(uintptr_t(sp + p.take_stack(sizeof v, align))), sizeof v); };
    if constexpr (kGeneral<T>) {
        if (p.general < 8) return from_general<T>(c.x[p.general++]);
        uint64_t v;
        from_stack(v, 8);
        return from_general<T>(v);
    } else if constexpr (kFloating<T> || std::is_same_v<T, unsigned __int128>) {
        T v;
        if (p.vector < 8) std::memcpy(&v, &c.v[p.vector++], sizeof v);
        else from_stack(v, sizeof(T) == 16 ? 16 : 8);
        return v;
    } else if constexpr (a64_floats<T>::count != 0) {
        using F = typename a64_floats<T>::type;
        constexpr uint32_t n = a64_floats<T>::count;
        static_assert(sizeof(T) == n * sizeof(F));
        T v;
        if (p.vector + n <= 8) for (uint32_t i = 0; i < n; ++i) std::memcpy(reinterpret_cast<char*>(&v) + i * sizeof(F), &c.v[p.vector++], sizeof(F));
        else { p.vector = 8; from_stack(v, 8); }
        return v;
    } else {
        static_assert(std::is_trivially_copyable_v<T>, "a class with its own copy constructor or destructor is passed as a pointer: take const T&");
        T v;
        if constexpr (sizeof(T) > 16) std::memcpy(&v, from_general<const void*>(read_argument<uint64_t>(c, p)), sizeof v);
        else {
            constexpr uint32_t n = uint32_t(sizeof(T) + 7) / 8;
            if constexpr (alignof(T) == 16) p.general = (p.general + 1) & ~1u;
            if (p.general + n <= 8) { std::memcpy(&v, &c.x[p.general], sizeof v); p.general += n; }
            else { p.general = 8; from_stack(v, alignof(T) == 16 ? 16 : 8); }
        }
        return v;
    }
}
// A reference parameter is a pointer.
template <class T> decltype(auto) argument(A64Context& c, Position& p) {
    if constexpr (std::is_reference_v<T>) return static_cast<T>(*read_argument<std::remove_reference_t<T>*>(c, p));
    else return read_argument<std::remove_cv_t<T>>(c, p);
}

template <class R> inline constexpr bool kInMemory = !std::is_void_v<R> && !std::is_reference_v<R> && !kGeneral<R> && !kFloating<R> && !std::is_same_v<R, unsigned __int128> &&
                                                     a64_floats<R>::count == 0 && (sizeof(std::conditional_t<std::is_void_v<R>, int, R>) > 16 || !std::is_trivially_copyable_v<R>);

template <class R> void write_result(A64Context& c, uint64_t memory, R&& value) {
    using T = std::remove_cvref_t<R>;
    if constexpr (kGeneral<T>) c.x[0] = to_general<T>(value);
    else if constexpr (kFloating<T> || std::is_same_v<T, unsigned __int128>) { c.v[0] = 0; std::memcpy(&c.v[0], &value, sizeof(T)); }
    else if constexpr (a64_floats<T>::count != 0) {
        using F = typename a64_floats<T>::type;
        for (uint32_t i = 0; i < a64_floats<T>::count; ++i) { c.v[i] = 0; std::memcpy(&c.v[i], reinterpret_cast<const char*>(&value) + i * sizeof(F), sizeof(F)); }
    } else if constexpr (kInMemory<T>) new (reinterpret_cast<void*>(uintptr_t(memory))) T(std::forward<R>(value));
    else std::memcpy(&c.x[0], &value, sizeof(T));
}
template <class R> R read_result(const A64Context& c) {
    if constexpr (kGeneral<R>) return from_general<R>(c.x[0]);
    else if constexpr (kFloating<R> || std::is_same_v<R, unsigned __int128>) { R v; std::memcpy(&v, &c.v[0], sizeof v); return v; }
    else if constexpr (a64_floats<R>::count != 0) {
        using F = typename a64_floats<R>::type;
        R v;
        for (uint32_t i = 0; i < a64_floats<R>::count; ++i) std::memcpy(reinterpret_cast<char*>(&v) + i * sizeof(F), &c.v[i], sizeof(F));
        return v;
    } else { static_assert(!kInMemory<R>, "give the function a place for this result yourself: x8"); R v; std::memcpy(&v, &c.x[0], sizeof v); return v; }
}

template <class R, class... A> void invoke(A64Context& c, R (*f)(A...)) {
    [[maybe_unused]] Position p;
    const uint64_t memory = c.x[8];
    const std::tuple<A64Context&, decltype(argument<A>(c, p))...> values{c, argument<A>(c, p)...};              // braces: from the first to the last
    const A64HostMode mode(c);
    const auto run = [&]<size_t... I>(std::index_sequence<I...>) -> R { return f(static_cast<A>(std::get<I + 1>(values))...); };
    if constexpr (std::is_void_v<R>) run(std::index_sequence_for<A...>{});
    else if constexpr (std::is_reference_v<R>) c.x[0] = to_general(&run(std::index_sequence_for<A...>{}));
    else write_result<R>(c, memory, run(std::index_sequence_for<A...>{}));
}
template <class R, class... A> void invoke(A64Context& c, R (*f)(A64Context&, A...)) {
    [[maybe_unused]] Position p;
    const uint64_t memory = c.x[8];
    const std::tuple<A64Context&, decltype(argument<A>(c, p))...> values{c, argument<A>(c, p)...};
    const A64HostMode mode(c);
    const auto run = [&]<size_t... I>(std::index_sequence<I...>) -> R { return f(c, static_cast<A>(std::get<I + 1>(values))...); };
    if constexpr (std::is_void_v<R>) run(std::index_sequence_for<A...>{});
    else if constexpr (std::is_reference_v<R>) c.x[0] = to_general(&run(std::index_sequence_for<A...>{}));
    else write_result<R>(c, memory, run(std::index_sequence_for<A...>{}));
}

template <class T> void write_argument(A64Context& c, Position& p, uint64_t stack, const T& v) {
    const auto to_stack = [&](const void* from, uint64_t bytes, uint64_t align) { std::memcpy(reinterpret_cast<void*>(uintptr_t(stack + p.take_stack(bytes, align))), from, bytes); };
    if constexpr (kGeneral<T>) {
        const uint64_t word = to_general(v);
        if (p.general < 8) c.x[p.general++] = word;
        else to_stack(&word, 8, 8);
    } else if constexpr (kFloating<T> || std::is_same_v<T, unsigned __int128>) {
        if (p.vector < 8) { c.v[p.vector] = 0; std::memcpy(&c.v[p.vector++], &v, sizeof v); }
        else to_stack(&v, sizeof v, sizeof(T) == 16 ? 16 : 8);
    } else if constexpr (a64_floats<T>::count != 0) {
        using F = typename a64_floats<T>::type;
        constexpr uint32_t n = a64_floats<T>::count;
        if (p.vector + n <= 8) for (uint32_t i = 0; i < n; ++i) { c.v[p.vector] = 0; std::memcpy(&c.v[p.vector++], reinterpret_cast<const char*>(&v) + i * sizeof(F), sizeof(F)); }
        else { p.vector = 8; to_stack(&v, sizeof v, 8); }
    } else {
        static_assert(std::is_trivially_copyable_v<T> && sizeof(T) <= 16, "pass a pointer to it");
        constexpr uint32_t n = uint32_t(sizeof(T) + 7) / 8;
        if constexpr (alignof(T) == 16) p.general = (p.general + 1) & ~1u;
        if (p.general + n <= 8) { std::memcpy(&c.x[p.general], &v, sizeof v); p.general += n; }
        else { p.general = 8; to_stack(&v, sizeof v, alignof(T) == 16 ? 16 : 8); }
    }
}

}  // namespace a64_abi

// The host function F as a function of the guest.
template <auto F> void a64_host(A64Context& c) { a64_abi::invoke(c, F); }

// Calls the guest from a host function. An A64Resume or A64ThreadEnd of the guest passes through.
template <class R = void, class... A> R a64_call(A64Context& c, uint64_t function, A... arguments) {
    const uint64_t sp = c.x[31], link = c.x[30], frame = c.x[29];
    const uint64_t stack = (sp - 16 * sizeof...(A)) & ~uint64_t(15);                    // more than they need
    c.x[31] = stack;
    [[maybe_unused]] a64_abi::Position p;
    (a64_abi::write_argument(c, p, stack, arguments), ...);
    a64_enter(c, function);
    c.x[31] = sp;
    c.x[30] = link;
    c.x[29] = frame;
    if constexpr (!std::is_void_v<R>) return a64_abi::read_result<R>(c);
}

// The arguments of `...`, and of a va_list that the guest passes (32 bytes: stack, gr_top, vr_top, gr_offs, vr_offs).
class A64VarArgs {
public:
    A64VarArgs(const A64Context& c, uint32_t named_general, uint32_t named_vector = 0) : c_(&c) { p_.general = named_general; p_.vector = named_vector; }
    explicit A64VarArgs(uint64_t va_list_address) : list_(va_list_address) {}
    template <class T> T next() {
        static_assert(a64_abi::kGeneral<T> || std::is_same_v<T, double>, "a float is a double here, a structure comes later");
        if (c_) return a64_abi::read_argument<T>(*c_, p_);
        return from_list<T>();
    }
private:
    struct List { uint64_t stack, gr_top, vr_top; int32_t gr_offs, vr_offs; };
    template <class T> T from_list() {
        List l;
        std::memcpy(&l, reinterpret_cast<const void*>(uintptr_t(list_)), sizeof l);
        constexpr bool general = a64_abi::kGeneral<T>;
        int32_t& offset = general ? l.gr_offs : l.vr_offs;
        uint64_t at;
        if (offset < 0) { at = (general ? l.gr_top : l.vr_top) + uint64_t(int64_t(offset)); offset += general ? 8 : 16; }
        else { at = l.stack; l.stack += 8; }
        std::memcpy(reinterpret_cast<void*>(uintptr_t(list_)), &l, sizeof l);
        uint64_t word;
        std::memcpy(&word, reinterpret_cast<const void*>(uintptr_t(at)), 8);
        if constexpr (general) return a64_abi::from_general<T>(word);
        else { T v; std::memcpy(&v, &word, sizeof v); return v; }
    }
    const A64Context* c_ = nullptr;
    a64_abi::Position p_;
    uint64_t list_ = 0;
};

}  // namespace nue::legacy::arm
