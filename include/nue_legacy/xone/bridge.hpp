// Bridge between recompiled x86-64 code and host code: what an address in the guest means, and how each side calls the other.
//
//   Guest calls an address     x64_call(c, target)  ->  bridge::call(c, target)  ->  a recompiled function, or a host function registered here
//   Host gives an address      u64 a = host<&my_function>("name")                    goes in an import table or a vtable (com.hpp)
//   Host calls the guest       int r = call_guest<int>(c, callback, a, b)            arguments and result with the Windows x64 convention
//
// Guest pointers are host pointers: a `T*` argument is the guest's pointer, nothing is translated. Types must have the size Windows gives them: `long` is
// int32_t, `wchar_t` is char16_t, `size_t` is uint64_t.
//
// There is one table of addresses per process, because the generated code calls a free function (x64_call). docs/LEGACY_XONE.md has a short example.
#pragma once
#include "nue_legacy/xone/x64_state.h"

#include <atomic>
#include <cstring>
#include <type_traits>
#include <utility>

namespace nue::legacy::xone {

// ---------------------------------------------------------------------------------------------------- addresses
namespace bridge {

// What a host function's address points to. The guest only calls it: it must not read the code there.
struct alignas(16) Slot { X64Function* function; const char* name; };

struct ImageMap {
    uint64_t base = 0, size = 0;
    const X64Entry* functions = nullptr;
    const uint32_t* first = nullptr;      // for every 16 bytes of the image, the first function at or after them
    uint32_t granules = 0, count = 0;
    char name[64] = {};
};
inline constexpr unsigned kMaxImages = 16;

struct Tables {
    uint64_t slots_base = 0;              // host functions: [slots_base, slots_base + slots_bytes)
    uint64_t slots_bytes = 0;
    std::atomic<uint32_t> image_count{0};
    ImageMap images[kMaxImages];
    std::atomic<bool> trace{false};
};
extern Tables tables;

// Gives `function` an address the guest can call. `name` is for logs and must live as long as the process. Thread safe.
uint64_t add_host(X64Function* function, const char* name);

// Memory in the same 4 GiB as the host functions, never freed: the C++ types that the layer throws and names (src/legacy/xone/cxx/types.hpp) have 32-bit
// addresses relative to types_image().
void* types_memory(uint64_t bytes);
uint64_t types_image();
uint32_t types_image_size();

// The recompiled functions of an image already in memory, sorted by RVA (the `<name>_functions` the recompiler writes). The array is kept, not copied.
bool add_image(const char* name, uint64_t base, uint64_t size, const X64Entry* functions, uint32_t count);
void remove_image(uint64_t base);

X64Function* find(uint64_t address);              // nullptr when nothing is registered there
const char* name_of(uint64_t address);            // the host function's name or the image's; "" when unknown
void set_trace(bool on);                          // logs every call of a host function made through an address

// A call to an address nobody registered. Never returns: logs and stops (set_fatal_handler).
[[noreturn]] void unknown_target(X64Context& c, uint64_t target);
void trace_call(X64Context& c, const Slot& slot);

// The body of x64_call.
inline void call(X64Context& c, uint64_t target) {
    if (target - tables.slots_base < tables.slots_bytes) {
        const Slot& slot = *reinterpret_cast<const Slot*>(target);
        if (tables.trace.load(std::memory_order_relaxed)) [[unlikely]] trace_call(c, slot);
        c.r[R11] = target;                // free in the calling convention; a function shared by several addresses reads which one was called
        return slot.function(c);
    }
    const uint32_t count = tables.image_count.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < count; ++i) {
        const ImageMap& image = tables.images[i];
        const uint64_t rva = target - image.base;
        if (rva >= image.size) continue;
        if ((rva >> 4) >= image.granules) break;
        for (uint32_t k = image.first[rva >> 4]; k < image.count && image.functions[k].rva <= rva; ++k)
            if (image.functions[k].rva == rva) return image.functions[k].function(c);
        break;
    }
    unknown_target(c, target);
}

}  // namespace bridge

// ---------------------------------------------------------------------------------------------------- stopping
// Something the layer cannot go on from: a missing import, a call to nowhere, a trap. The handler may show the text; it must not return (if it does, or there
// is none, the process is aborted). The text has already been written to NUE's log and to stderr.
using FatalHandler = void (*)(const char* text);
void set_fatal_handler(FatalHandler handler);
[[noreturn]] void fatal(const char* format, ...);

// ---------------------------------------------------------------------------------------------------- calling convention
template <class T> inline constexpr bool in_register = sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8;
template <> inline constexpr bool in_register<void> = true;

// Argument `index` (from 0) of the host function that is running. Valid until the function calls the guest: read them all first.
template <class T> inline T argument(X64Context& c, unsigned index) {
    static constexpr unsigned kInteger[4] = {RCX, RDX, R8, R9};
    if constexpr (std::is_reference_v<T>) {
        return *argument<std::remove_reference_t<T>*>(c, index);
    } else {
        static_assert(std::is_trivially_copyable_v<T>, "pass it by pointer");
        T value;
        if constexpr (std::is_floating_point_v<T>) {
            const void* from = index < 4 ? static_cast<const void*>(&c.v[index]) : reinterpret_cast<const void*>(c.r[RSP] + 8 + 8 * uint64_t(index));
            std::memcpy(&value, from, sizeof value);
        } else {
            uint64_t word = 0;
            if (index < 4) word = c.r[kInteger[index]];
            else std::memcpy(&word, reinterpret_cast<const void*>(c.r[RSP] + 8 + 8 * uint64_t(index)), 8);
            if constexpr (std::is_same_v<T, bool>) value = (word & 0xFF) != 0;
            else if constexpr (in_register<T>) std::memcpy(&value, &word, sizeof value);
            else std::memcpy(&value, reinterpret_cast<const void*>(word), sizeof value);     // larger structures come as a pointer to a copy
        }
        return value;
    }
}

template <class T> inline void set_result(X64Context& c, const T& value) {
    if constexpr (std::is_floating_point_v<T>) {
        std::memcpy(&c.v[0], &value, sizeof value);
    } else {
        static_assert(in_register<T> && std::is_trivially_copyable_v<T>);
        uint64_t word = 0;
        std::memcpy(&word, &value, sizeof value);
        c.r[RAX] = word;
    }
}
inline void return_to_guest(X64Context& c) { c.r[RSP] += 8; }       // `ret`

// The arguments of a function with `...`: 8 bytes each. `va_list` in the guest is a pointer to the next one, so `v*printf` get theirs with VarArgs(pointer).
class VarArgs {
public:
    explicit VarArgs(const void* list) : next_(static_cast<const uint8_t*>(list)) {}
    VarArgs(X64Context& c, unsigned fixed) {                         // `fixed`: how many named arguments come before
        uint64_t* home = reinterpret_cast<uint64_t*>(c.r[RSP] + 8);  // the caller always leaves room for the four registers
        home[0] = c.r[RCX]; home[1] = c.r[RDX]; home[2] = c.r[R8]; home[3] = c.r[R9];
        next_ = reinterpret_cast<const uint8_t*>(home + fixed);      // a float in `...` also travels in the integer register
    }
    template <class T> T get() {
        static_assert(in_register<T>);
        T value;
        std::memcpy(&value, next_, sizeof value);
        next_ += 8;
        return value;
    }
private:
    const uint8_t* next_;
};

// ---------------------------------------------------------------------------------------------------- host function -> guest address
namespace detail {

template <class T> inline constexpr bool is_context = std::is_same_v<std::remove_cv_t<std::remove_reference_t<T>>, X64Context>;

template <class R, class Call> inline void finish(X64Context& c, Call&& run) {
    if constexpr (std::is_void_v<R>) { run(); return_to_guest(c); }
    else if constexpr (std::is_reference_v<R>) { auto* p = &run(); set_result(c, p); return_to_guest(c); }
    else { const R result = run(); set_result(c, result); return_to_guest(c); }
}

template <auto F> struct Thunk;

// Free functions. A first parameter `X64Context&` is not an argument of the guest: it receives the context.
template <class R, class... A, R (*F)(A...)> struct Thunk<F> {
    static_assert(std::is_void_v<R> || std::is_reference_v<R> || in_register<R>, "a larger result is a pointer in the first argument: take it as one and return it");
    static void run(X64Context& c) { go(c, std::index_sequence_for<A...>{}); }
private:
    template <size_t... I> static void go(X64Context& c, std::index_sequence<I...>) { finish<R>(c, [&]() -> R { return F(one<A, I>(c)...); }); }
    static constexpr bool kContext = [] { bool first = true, r = false; ((r = first ? is_context<A> : r, first = false), ...); return r; }();
    template <class T, size_t I> static decltype(auto) one(X64Context& c) {
        if constexpr (I == 0 && is_context<T>) return (c);
        else return argument<T>(c, unsigned(I) - (kContext ? 1 : 0));
    }
};
template <class R, class... A, R (*F)(A...) noexcept> struct Thunk<F> : Thunk<static_cast<R (*)(A...)>(F)> {};

// Methods of a COM object whose interface pointer is an `Interface*` (a base class of T, or T itself).
template <class Interface, auto M> struct Method;
template <class Interface, class T, class R, class... A, R (T::*M)(A...)> struct Method<Interface, M> {
    static_assert(std::is_void_v<R> || std::is_reference_v<R> || in_register<R>, "a larger result is a pointer in the first argument after `this`: take it as one and return it");
    static void run(X64Context& c) { go(c, std::index_sequence_for<A...>{}); }
private:
    static constexpr bool kContext = [] { bool first = true, r = false; ((r = first ? is_context<A> : r, first = false), ...); return r; }();
    template <class P, size_t I> static decltype(auto) one(X64Context& c) {
        if constexpr (I == 0 && is_context<P>) return (c);
        else return argument<P>(c, unsigned(I) + (kContext ? 0 : 1));
    }
    template <size_t... I> static void go(X64Context& c, std::index_sequence<I...>) {
        T* self = static_cast<T*>(reinterpret_cast<Interface*>(c.r[RCX]));
        finish<R>(c, [&]() -> R { return (self->*M)(one<A, I>(c)...); });
    }
};

}  // namespace detail

// The X64Function that reads F's arguments, calls it and returns to the guest.
template <auto F> inline constexpr X64Function* adapt = &detail::Thunk<F>::run;

// The address of F for the guest; always the same one.
template <auto F> inline uint64_t host(const char* name = "") {
    static const uint64_t address = bridge::add_host(adapt<F>, name);
    return address;
}

// ---------------------------------------------------------------------------------------------------- host -> guest
// Calls a guest address (recompiled or host function) from a host function that received `c`, or from a thread attached to the guest (current(), threads.hpp).
// The guest's stack is used below its present top and left as it was.
uint64_t return_address();                        // what the guest finds as return address: an address that stops the program if it is called

// Who enters the guest. A program with its own exception handling must know every place where the host called it, and which are the first of a thread: it gives
// its two functions here (the recompiler's x64_call_guest and x64_start_guest) before starting the title. They put the integer arguments in the registers and in
// the stack, call, restore the stack pointer and return rax. Vector registers are already set.
using GuestCall = uint64_t (*)(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count);
void set_guest_call(GuestCall call, GuestCall start);
namespace detail {
uint64_t enter_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count);        // the layer's own
inline GuestCall guest_call = &enter_guest, guest_start = &enter_guest;
template <class R, class... A> inline R enter(GuestCall how, X64Context& c, uint64_t target, A... args) {
    uint64_t words[sizeof...(A) + 1];
    unsigned index = 0;
    [[maybe_unused]] auto put = [&](auto value) {
        using T = decltype(value);
        static_assert(in_register<T> && std::is_trivially_copyable_v<T>, "pass a pointer to it");
        uint64_t word = 0;
        std::memcpy(&word, &value, sizeof value);
        if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) word = uint64_t(int64_t(value));
        if constexpr (std::is_floating_point_v<T>) if (index < 4) { c.v[index] = V256{}; std::memcpy(&c.v[index], &value, sizeof value); }
        words[index++] = word;
    };
    (put(args), ...);
    [[maybe_unused]] const uint64_t rax = how(c, target, words, index);
    if constexpr (!std::is_void_v<R>) {
        static_assert(in_register<R>);
        R result;
        if constexpr (std::is_same_v<R, bool>) result = (rax & 0xFF) != 0;
        else if constexpr (std::is_floating_point_v<R>) std::memcpy(&result, &c.v[0], sizeof result);
        else std::memcpy(&result, &rax, sizeof result);
        return result;
    }
}
}  // namespace detail
template <class R = void, class... A> inline R call_guest(X64Context& c, uint64_t target, A... args) { return detail::enter<R>(detail::guest_call, c, target, args...); }
template <class R = void, class... A> inline R call_guest(X64Context& c, const void* target, A... args) {
    return call_guest<R>(c, reinterpret_cast<uint64_t>(target), args...);
}
// The same for the first function of a thread or a fiber: there is nothing of the guest below it.
template <class R = void, class... A> inline R start_guest(X64Context& c, uint64_t target, A... args) { return detail::enter<R>(detail::guest_start, c, target, args...); }

// The guest's context of the thread (or fiber) that is running. A host thread that never ran guest code gets a stack, a TEB and a context the first time;
// they go when it ends. Implemented by the layer's threads.
X64Context& current();

// Compile-time check that x64_context.h and x64_state.h describe the same structure.
#define NUE_XONE_CHECK_CONTEXT()                                                                                                                     \
    static_assert(offsetof(X64Context, r) == 0 && offsetof(X64Context, v) == 128 && offsetof(X64Context, cf) == 640 && offsetof(X64Context, mxcsr) == 648 \
                  && offsetof(X64Context, gs_base) == 656 && sizeof(X64Context) >= 672, "x64_context.h and nue_legacy/xone/x64_state.h do not agree")

}  // namespace nue::legacy::xone
