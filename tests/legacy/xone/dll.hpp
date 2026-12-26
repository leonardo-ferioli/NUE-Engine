// One script for a library of the layer and for the same library of this Windows, called by name with the guest's calling convention:
//   template <class S> void script(Log& log) { log("%d", S::template call<int>("atoi", "12")); }
#pragma once
#include "both.hpp"
#include "nue_legacy/xone/library.hpp"

namespace both {
inline HMODULE g_real;
inline const char* g_library;
inline bool open_library(const char* name) {
    g_library = name;
    add_builtin_libraries();
#if defined(_WIN32)
    g_real = ::LoadLibraryExA(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return g_real != nullptr;
#else
    return true;
#endif
}
struct Ours {
    template <class R, class... A> static R call(const char* name, A... a) { return call_guest<R>(current(), resolve_import(g_library, name, 0), a...); }
    template <auto F> static uint64_t callback() { return host<F>("callback"); }
};
#if defined(_WIN32)
struct Theirs {
    template <class R, class F, class... A> static R call(const char* name, F f, A... a) {
        const FARPROC p = ::GetProcAddress(g_real, name);
        if (!p) { std::printf("  FAIL %s is not in %s\n", name, g_library); ++nue_test::failures(); return R(); }
        if constexpr (std::is_same_v<F, float> || (std::is_same_v<A, float> || ...) || std::is_same_v<F, double>) return reinterpret_cast<R (*)(F, A...)>(p)(f, a...);
        else return reinterpret_cast<R (*)(F, ...)>(p)(f, a...);
    }
    template <class R> static R call(const char* name) { return reinterpret_cast<R (*)()>(::GetProcAddress(g_real, name))(); }
    template <auto F> static uint64_t callback() { return reinterpret_cast<uint64_t>(F); }
};
#else
struct Theirs;
#endif
#define COMPARE_DLL(name) compare<Ours, Theirs>(#name, []<class S>(Log& log) { name<S>(log); })
}  // namespace both
