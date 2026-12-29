#include "process/system_modules.hpp"

#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/nid.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace nue::legacy::ps4::system::process {
namespace {

struct Known { std::mutex mutex; std::vector<std::string> names{"libkernel"}; };              // [i] has the handle kLibkernel + i
Known& known() { static auto* k = new Known; return *k; }

std::string_view stem(std::string_view path) {
    if (const size_t slash = path.find_last_of('/'); slash != path.npos) path.remove_prefix(slash + 1);
    for (const std::string_view ending : {".sprx", ".prx"})
        if (path.size() > ending.size() && path.substr(path.size() - ending.size()) == ending) { path.remove_suffix(ending.size()); break; }
    return path;
}

// The libraries of a module: sets of names inside the one file. They begin like the module, libkernel's POSIX names apart.
std::vector<std::string> libraries_of(const std::string& module) {
    struct Search { const std::string& module; std::vector<std::string> found; } search{module, {module}};
    for_each_export([](void* user, const char* library, const Export&) {
        Search& s = *static_cast<Search*>(user);
        const std::string_view name = library;
        const bool posix = s.module == "libkernel" && name == "libScePosix";
        if (!posix && (name.substr(0, s.module.size()) != s.module || has_module(name))) return;            // libSceFontFt is another module, not a part of libSceFont
        if (std::find(s.found.begin(), s.found.end(), name) == s.found.end()) s.found.emplace_back(name);
    }, &search);
    return std::move(search.found);
}

}  // namespace

int32_t system_module(std::string_view name) {
    const std::string_view module = stem(name);
    if (module.empty() || !has_module(module)) return 0;
    Known& all = known();
    std::lock_guard lock(all.mutex);
    auto place = std::find(all.names.begin(), all.names.end(), module);
    if (place == all.names.end()) place = all.names.emplace(all.names.end(), module);
    return kLibkernel + int32_t(place - all.names.begin());
}

std::string system_module_name(int32_t handle) {
    Known& all = known();
    std::lock_guard lock(all.mutex);
    if (handle < kLibkernel || size_t(handle - kLibkernel) >= all.names.size()) return {};
    return all.names[size_t(handle - kLibkernel)] + ".sprx";
}

std::vector<int32_t> system_modules() {
    Known& all = known();
    std::lock_guard lock(all.mutex);
    std::vector<int32_t> handles(all.names.size());
    for (size_t i = 0; i < handles.size(); ++i) handles[i] = kLibkernel + int32_t(i);
    return handles;
}

uint64_t system_symbol(int32_t handle, std::string_view name) {
    const std::string module(stem(system_module_name(handle)));
    if (module.empty()) return 0;
    const Nid nid = nid_of(name);
    for (const std::string& library : libraries_of(module)) {
        const uint64_t replaced = overridden(library, nid);
        if (replaced) return replaced;
        if (const Export* const e = find_export(library, nid)) return resolve_import(library, nid, e->function);
    }
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
