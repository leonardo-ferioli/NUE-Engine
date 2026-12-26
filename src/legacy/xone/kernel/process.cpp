// The process: errors, modules, debugging output, the end.
#include "kernel/api.hpp"
#include "loader/modules.hpp"

#include <cstring>

namespace nue::legacy::xone {
namespace { std::atomic<RaiseHook> g_raise{nullptr}; }
void set_raise_hook(RaiseHook hook) { g_raise = hook; }
}  // namespace nue::legacy::xone

namespace nue::legacy::xone::kernel {

uint32_t GetLastError() { return last_error(); }
void SetLastError(uint32_t error) { set_last_error(error); }
// Obfuscated so that a title that forgets to decode does not work by chance.
constexpr uint64_t kCookie = 0x5A3C96E1B47D28F0ull;
uint64_t EncodePointer(uint64_t p) { return (p << 17 | p >> 47) ^ kCookie; }
uint64_t DecodePointer(uint64_t p) { p ^= kCookie; return p >> 17 | p << 47; }

void OutputDebugStringA(const char* text) {
    if (!text) return;
    size_t n = std::strlen(text);
    while (n && (text[n - 1] == '\n' || text[n - 1] == '\r')) --n;
    if (n) NUE_LOGD("title", "%.*s", int(std::min<size_t>(n, 4000)), text);
}
void OutputDebugStringW(const char16_t* text) { if (text) OutputDebugStringA(utf8(text).c_str()); }

void DebugBreak(X64Context& c) { uint64_t from; std::memcpy(&from, reinterpret_cast<const void*>(c.r[RSP]), 8); trap(c, from, "DebugBreak"); }

// The search for a handler belongs to the program that has the recompiled functions and their unwind tables: it gives a hook (set_raise_hook).
void RaiseException(X64Context& c, uint32_t code, uint32_t flags, uint32_t count, const uint64_t* arguments) {
    if (code == 0x406D1388 && count >= 3 && arguments) {     // how a program names a thread for Visual Studio
        const char* name = reinterpret_cast<const char*>(arguments[1]);
        const uint32_t id = uint32_t(arguments[2]);
        if (name && (id == ~0u || id == self().id)) nue_thread_set_current_name(name);
        return;
    }
    if (const RaiseHook hook = g_raise) return hook(c, code, flags, count, arguments);
    fatal("xone: the title raised exception %08x and the host program has no handler (set_raise_hook)", code);
}

uint64_t LoadLibraryExW(const char16_t* name, Handle, uint32_t) {
    const uint64_t m = name ? find_module(utf8(name).c_str()) : 0;
    if (!m) { set_last_error(ERROR_MOD_NOT_FOUND_); NUE_LOGW("xone", "LoadLibrary(%s): not found", name ? utf8(name).c_str() : ""); }
    return m;
}
uint64_t LoadLibraryW(const char16_t* name) { return LoadLibraryExW(name, 0, 0); }
Bool FreeLibrary(uint64_t module) { return is_module(module) ? 1 : fail(126); }         // modules stay until the process ends
uint64_t GetProcAddress(uint64_t module, const char* name) {
    const uint64_t word = reinterpret_cast<uint64_t>(name);
    const uint64_t a = word >> 16 ? module_export(module, name, 0) : module_export(module, nullptr, uint16_t(word));
    if (!a) set_last_error(is_module(module) ? ERROR_PROC_NOT_FOUND_ : ERROR_MOD_NOT_FOUND_);
    return a;
}
uint64_t GetModuleHandleW(const char16_t* name) {
    const uint64_t m = name ? find_module(utf8(name).c_str()) : main_module();
    if (!m) set_last_error(ERROR_MOD_NOT_FOUND_);
    return m;
}
Bool DisableThreadLibraryCalls(uint64_t module) { disable_thread_calls(module); return 1; }
void ExitProcess(uint32_t code) { exit_title(int(code)); }

}  // namespace nue::legacy::xone::kernel
