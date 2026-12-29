// libSceSysmodule: the system modules that a title loads by number before it uses them. What the layer has is there from the start; what the title brings itself is started here.
#include "process/sysmodule.hpp"
#include "process/functions.hpp"
#include "process/loads.hpp"
#include "process/log.hpp"
#include "process/module_info.hpp"
#include "process/system_modules.hpp"

#include "memory/limits.hpp"

#include <cstdio>
#include <map>
#include <mutex>

namespace nue::legacy::ps4::system::process {
namespace {

constexpr int32_t kInvalidValue = static_cast<int32_t>(0x805A1000u), kUnloaded = static_cast<int32_t>(0x805A1001u);
constexpr uint32_t kInternal = 0x80000000;

struct Loaded { int32_t handle = 0, times = 0; };
struct Books { std::mutex mutex; std::map<uint32_t, Loaded> by_id; };
Books& books() { static auto* b = new Books; return *b; }

int32_t load(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, int32_t* answer) {
    const SystemModuleId* const wanted = system_module_id(id);
    if (!wanted) {
        char text[64];
        std::snprintf(text, sizeof text, "sceSysmoduleLoadModule: no system module has the number %x", id);
        log_once(text);
        return kInvalidValue;
    }
    if (memory::sdk_version() != ~0u && memory::sdk_version() > wanted->last_sdk) return kInvalidValue;
    if (wanted->flags & kForDevelopers) return 0;
    const int32_t handle = load_and_start(c, file_name(*wanted).c_str(), arguments, pointer, answer);
    if (handle < 0) return kernel_error(-handle);
    Books& all = books();
    std::lock_guard lock(all.mutex);
    Loaded& m = all.by_id[id];
    m.handle = handle;
    ++m.times;
    return 0;
}

int32_t unload(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, int32_t* answer) {
    if (!system_module_id(id)) return kInvalidValue;
    int32_t handle = 0;
    {
        Books& all = books();
        std::lock_guard lock(all.mutex);
        const auto m = all.by_id.find(id);
        if (m == all.by_id.end() || m->second.times == 0) return kUnloaded;
        --m->second.times;
        handle = m->second.handle;
    }
    const int32_t r = stop_and_unload(c, handle, arguments, pointer, answer);
    return r < 0 ? kernel_error(-r) : 0;
}

int32_t number_is_loaded(uint32_t id) {
    const SystemModuleId* const wanted = system_module_id(id);
    if (!wanted) return kInvalidValue;
    {
        Books& all = books();
        std::lock_guard lock(all.mutex);
        const auto m = all.by_id.find(id);
        if (m != all.by_id.end() && m->second.times > 0) return 0;
    }
    const Module* const own = module_named(file_name(*wanted));             // the program may need it, and then it is there without having been asked for
    return own && is_loaded(*own) ? 0 : kUnloaded;
}

}  // namespace

int32_t sceSysmoduleLoadModule(X64Context& c, uint32_t id) { return id & kInternal || (id & 0xFFFF) == 0 ? kInvalidValue : load(c, id & 0xFFFF, 0, 0, nullptr); }
int32_t sceSysmoduleUnloadModule(X64Context& c, uint32_t id) { return id & kInternal || (id & 0xFFFF) == 0 ? kInvalidValue : unload(c, id & 0xFFFF, 0, 0, nullptr); }
int32_t sceSysmoduleIsLoaded(uint32_t id) { return id & kInternal || (id & 0xFFFF) == 0 ? kInvalidValue : number_is_loaded(id & 0xFFFF); }

int32_t sceSysmoduleLoadModuleInternal(X64Context& c, uint32_t id) { return load(c, id | kInternal, 0, 0, nullptr); }
int32_t sceSysmoduleUnloadModuleInternal(X64Context& c, uint32_t id) { return unload(c, id | kInternal, 0, 0, nullptr); }
int32_t sceSysmoduleIsLoadedInternal(uint32_t id) { return number_is_loaded(id | kInternal); }
int32_t sceSysmoduleLoadModuleInternalWithArg(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, uint32_t flags, int32_t* answer) {
    return flags ? kInvalidValue : load(c, id | kInternal, arguments, pointer, answer);
}
int32_t sceSysmoduleUnloadModuleInternalWithArg(X64Context& c, uint32_t id, uint64_t arguments, uint64_t pointer, uint32_t flags, int32_t* answer) {
    return flags ? kInvalidValue : unload(c, id | kInternal, arguments, pointer, answer);
}
int32_t sceSysmoduleGetModuleHandleInternal(uint32_t id, int32_t* out) {
    const SystemModuleId* const wanted = system_module_id(id | kInternal);
    if (!wanted || !out) return kInvalidValue;
    const Module* const own = module_named(file_name(*wanted));
    const int32_t handle = own && is_loaded(*own) ? own->handle : system_module(file_name(*wanted));
    if (!handle) return kUnloaded;
    *out = handle;
    return 0;
}
int32_t sceSysmoduleGetModuleInfoForUnwind(uint64_t address, uint32_t where, ModuleInfoForUnwind* out) { return sceKernelGetModuleInfoForUnwind(address, where, out); }
int32_t sceSysmoduleIsCalledFromSysModule() { return 0; }
int32_t sceSysmoduleIsCameraPreloaded() { return 0; }
int32_t sceSysmoduleMapLibcForLibkernel() { return 0; }
int32_t sceSysmodulePreloadModuleForLibkernel() { return 0; }

}  // namespace nue::legacy::ps4::system::process
