// What a function throws, on either side, as one line: every type a catch block could name, and std::exception's text.
#pragma once
#include "dll.hpp"
#include "nue_legacy/xone/exceptions.hpp"

namespace both {
inline std::string g_thrown;
inline int32_t g_thrown_code;                               // of a Platform::Exception
inline std::string describe(uint64_t object, uint64_t info, uint64_t image) {
    const auto word = [](uint64_t p) { uint32_t v; std::memcpy(&v, reinterpret_cast<const void*>(p), 4); return v; };
    const uint64_t list = image + word(info + 12);
    char t[512];
    std::snprintf(t, sizeof t, "attributes %x destructor %d", word(info), word(info + 4) != 0);
    std::string s = t;
    for (uint32_t i = 0; i < word(list); ++i) {
        const uint64_t type = image + word(list + 4 + 4 * i);
        std::snprintf(t, sizeof t, " | %s %x at %d,%d,%d size %u copy %d", reinterpret_cast<const char*>(image + word(type + 4) + 16), word(type), int(word(type + 8)), int(word(type + 12)), int(word(type + 16)), word(type + 20), word(type + 24) != 0);
        s += t;
    }
    if (word(info) & 16) {
        uint64_t handle, about;
        std::memcpy(&handle, reinterpret_cast<const void*>(object), 8);
        std::memcpy(&about, reinterpret_cast<const void*>(handle - 8), 8);
        g_thrown_code = int32_t(word(handle + 0x40));
        std::snprintf(t, sizeof t, " | code %x information at %d size %x", word(handle + 0x40), int(about - handle), word(about + 0x38));
        s += t;
    } else {
        const char* text;
        std::memcpy(&text, reinterpret_cast<const void*>(object + 8), 8);
        s += std::string(" | \"") + (text ? text : "") + "\"";
    }
    return s;
}
struct Left {};
inline void throw_here(X64Context&, uint64_t object, uint64_t info) {
    uint32_t attributes;
    std::memcpy(&attributes, reinterpret_cast<const void*>(info), 4);
    if (attributes & 16) {                                  // the same as a real throw: what it is, is written with the object
        uint64_t handle, about;
        std::memcpy(&handle, reinterpret_cast<const void*>(object), 8);
        std::memcpy(&about, reinterpret_cast<const void*>(handle - 8), 8);
        std::memcpy(&info, reinterpret_cast<const void*>(about + 0x30), 8);
    }
    g_thrown = describe(object, info, bridge::types_image());
    throw Left{};
}
#if defined(_WIN32)
inline LONG CALLBACK first_chance(EXCEPTION_POINTERS* e) {
    const auto* r = e->ExceptionRecord;
    if (r->ExceptionCode == 0xE06D7363 && r->NumberParameters == 4 && r->ExceptionInformation[2] && !std::strstr(reinterpret_cast<const char*>(r->ExceptionInformation[3] + *reinterpret_cast<const uint32_t*>(r->ExceptionInformation[3] + *reinterpret_cast<const uint32_t*>(r->ExceptionInformation[3] + *reinterpret_cast<const uint32_t*>(r->ExceptionInformation[2] + 12) + 4) + 4) + 16), "Left@both"))
        g_thrown = describe(r->ExceptionInformation[1], r->ExceptionInformation[2], r->ExceptionInformation[3]);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif
inline void catch_throws() {
    ExceptionHooks hooks;
    hooks.throw_cxx = &throw_here;
    set_exception_hooks(hooks);
#if defined(_WIN32)
    ::AddVectoredExceptionHandler(1, &first_chance);
#endif
}
// Runs `f`; what it threw, or "nothing".
template <class F> std::string thrown(F&& f) {
    g_thrown = "nothing";
    const uint64_t stack = current().r[RSP];
    try { f(); } catch (...) {}
    current().r[RSP] = stack;
    return g_thrown;
}
}  // namespace both
