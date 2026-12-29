// Modules loaded, asked for their functions, listed and unloaded while the title runs.
#include "process/functions.hpp"
#include "process/loads.hpp"
#include "process/log.hpp"
#include "process/module_info.hpp"
#include "process/system_modules.hpp"

#include "nue_legacy/ps4/bridge/nid.hpp"
#include "threads/thread_atexit.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system::process {
namespace {

struct Loads { std::mutex mutex; std::map<int32_t, int32_t> count; };       // by handle, those of the title's own modules
Loads& loads() { static auto* l = new Loads; return *l; }
int32_t change_loads(int32_t handle, int32_t by) {
    Loads& all = loads();
    std::lock_guard lock(all.mutex);
    int32_t& count = all.count[handle];
    return count = std::max(0, count + by);
}

constexpr size_t kMaxModulePath = 0x400, kMaxSymbol = 0xA00;
size_t length(const char* text, size_t most) { size_t n = 0; while (n < most && text[n]) ++n; return n; }

int32_t kernel(int32_t result) { return result < 0 ? kernel_error(-result) : result; }

int32_t check_path(const char* path) {
    if (!path) return kEFAULT;
    const size_t n = length(path, kMaxModulePath);
    return n == kMaxModulePath ? kENAMETOOLONG : n == 0 ? kEINVAL : 0;
}

int32_t list(int32_t* handles, uint64_t capacity, uint64_t* count, bool with_systems) {
    if (!handles || !count) return kernel_error(kEFAULT);
    std::vector<int32_t> all;
    for_each_module([&](const Module& m) { if (is_loaded(m)) all.push_back(m.handle); });
    if (with_systems) for (const int32_t handle : system_modules()) all.push_back(handle);
    *count = all.size();
    if (all.size() > capacity) return kernel_error(kENOMEM);
    std::copy(all.begin(), all.end(), handles);
    return 0;
}

}  // namespace

int32_t loads_of(int32_t handle) { return change_loads(handle, 0); }

int32_t load_and_start(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, int32_t* answer) {
    if (const Module* const m = module_named(path)) {
        if (m->program) return m->handle;
        const bool had = m->started;
        const int32_t said = start_module(c, *m, arguments, pointer);       // once: when another thread is starting it this waits, and then says the same
        if (said < 0 && !m->started && !m->needed) {
            if (answer) *answer = said;
            return -kEINVAL;
        }
        if (!had && answer) *answer = said;
        change_loads(m->handle, 1);
        return m->handle;
    }
    if (const int32_t handle = system_module(path)) return handle;
    log_once(std::string("the title loads the module ") + path + ", and nobody has it: recompile that file and give it to load_module before start_title");
    return -kENOENT;
}

int32_t stop_and_unload(X64Context& c, int32_t handle, uint64_t arguments, uint64_t pointer, int32_t* answer) {
    if (!system_module_name(handle).empty()) return 0;                      // the console's own stay; so do ours
    const Module* const m = loaded_module(handle);
    if (!m) return -kESRCH;
    if (m->program) return -kEINVAL;
    if (change_loads(handle, -1) > 0 || m->needed) return 0;
    if (!may_unload(c, *m)) {
        change_loads(handle, 1);
        return -kEBUSY;
    }
    const int32_t said = stop_module(c, *m, arguments, pointer);
    if (answer) *answer = said;
    unload_module(*m);
    return 0;
}

// ---------------------------------------------------------------------------------------------------- the functions
int32_t sceKernelLoadStartModule(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, uint32_t flags, const void* option, int32_t* answer) {
    if (!path) return kernel_error(kEFAULT);
    if (flags || option) return kernel_error(kEINVAL);
    if (const int32_t wrong = check_path(path)) return kernel_error(wrong);
    return kernel(load_and_start(c, path, arguments, pointer, answer));
}
int32_t sceKernelLoadStartModuleForSysmodule(X64Context& c, const char* path, uint64_t arguments, uint64_t pointer, uint32_t flags, const void*, int32_t* answer) {
    constexpr uint32_t kSayWhy = 0x10000;                                   // a start that refuses has an error of its own (ESTART)
    if (const int32_t wrong = check_path(path)) return kernel_error(wrong);
    const int32_t r = load_and_start(c, path, arguments, pointer, answer);
    return r == -kEINVAL && (flags & kSayWhy) ? kernel_error(100) : kernel(r);
}
int32_t sceKernelStopUnloadModule(X64Context& c, int32_t handle, uint64_t arguments, uint64_t pointer, uint32_t flags, const void* option, int32_t* answer) {
    if (flags || option) return kernel_error(kEINVAL);
    return kernel(stop_and_unload(c, handle, arguments, pointer, answer));
}

int32_t sceKernelDlsym(int32_t handle, const char* name, uint64_t* out) {
    if (!name || !out) return kernel_error(kEFAULT);
    const size_t n = length(name, kMaxSymbol);
    if (n == kMaxSymbol) return kernel_error(kENAMETOOLONG);
    *out = 0;
    if (const Module* const m = loaded_module(handle)) *out = find_symbol(*m, nid_of({name, n}));
    else {
        const std::string module = system_module_name(handle);
        if (module.empty()) return kernel_error(kESRCH);
        *out = system_symbol(handle, {name, n});
        if (!*out) log_once(module + " has no " + name + ", which the title asks for by name");
    }
    return *out ? 0 : kernel_error(kESRCH);
}

int32_t sceKernelGetModuleList(int32_t* handles, uint64_t capacity, uint64_t* count) { return list(handles, capacity, count, true); }
int32_t sceKernelGetModuleListInternal(int32_t* handles, uint64_t capacity, uint64_t* count) { return list(handles, capacity, count, true); }
int32_t sceKernelGetModuleList2(int32_t* handles, uint64_t capacity, uint64_t* count) { return list(handles, capacity, count, false); }
int32_t sceKernelGetExecutableModuleHandle() { return 0; }

}  // namespace nue::legacy::ps4::system::process
