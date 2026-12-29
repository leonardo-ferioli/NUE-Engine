// The tables of the console's libraries (library.hpp).
#include "nue_legacy/ps4/bridge/library.hpp"

#include "nue/core.h"

#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace nue::legacy::ps4 {
namespace {

struct Library {
    std::string name, module;
    std::vector<std::pair<const Export*, size_t>> tables;
    std::unordered_map<std::string, const Export*> by_nid;
};
struct Registry {
    std::recursive_mutex mutex;
    std::vector<std::unique_ptr<Library>> libraries;
    std::map<std::string, uint64_t> overrides, stubs;       // "library!NID"
    const char* (*names)(const char* nid) = nullptr;
};
Registry& registry() { static auto* r = new Registry; return *r; }

Library* find_library(std::string_view name) { for (auto& l : registry().libraries) if (l->name == name) return l.get(); return nullptr; }

void missing_import(X64Context& c) {
    uint64_t from = 0;
    if (c.r[RSP]) std::memcpy(&from, X64_MEM(c.r[RSP]), 8);
    char where[96];
    x64::fatal("ps4: %s is not implemented (called from %s)", x64::name_of(c.r[R11]), x64::describe(from, where, sizeof where));
}

}  // namespace

void add_library(const char* library, const char* module, const Export* exports, size_t count) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    Library* l = find_library(library);
    if (!l) { r.libraries.push_back(std::make_unique<Library>()); l = r.libraries.back().get(); l->name = library; l->module = module; }
    for (const auto& t : l->tables) if (t.first == exports) return;
    l->tables.emplace_back(exports, count);
    for (size_t i = 0; i < count; ++i) l->by_nid[std::string(std::string_view(nid_of(exports[i].name)))] = &exports[i];
}

const Export* find_export(std::string_view library, std::string_view nid) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const Library* l = find_library(library);
    if (!l) return nullptr;
    const auto it = l->by_nid.find(std::string(nid));
    return it == l->by_nid.end() ? nullptr : it->second;
}

bool has_module(std::string_view module) {
    for (const std::string_view end : {".prx", ".sprx"})
        if (module.size() > end.size() && module.substr(module.size() - end.size()) == end) { module.remove_suffix(end.size()); break; }
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& l : r.libraries) if (l->module == module) return true;
    return false;
}

void override_import(const char* library, const char* name, uint64_t address) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    r.overrides[std::string(library) + "!" + std::string(std::string_view(nid_of(name)))] = address;
}

uint64_t overridden(std::string_view library, std::string_view nid) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.overrides.empty()) return 0;
    const auto it = r.overrides.find(std::string(library) + "!" + std::string(nid));
    return it == r.overrides.end() ? 0 : it->second;
}

uint64_t resolve_import(std::string_view library, std::string_view nid, bool function) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    if (const uint64_t address = overridden(library, nid)) return address;
    const std::string key = std::string(library) + "!" + std::string(nid);
    const Export* e = find_export(library, nid);
    if (e && e->address && e->status != Status::Missing) return e->address();
    uint64_t& stub = r.stubs[key];
    if (!stub) {
        const char* known = e ? e->name : r.names ? r.names(std::string(nid).c_str()) : nullptr;
        auto* text = new std::string(known ? std::string(library) + "!" + known : key);      // names live as long as the table of functions
        if (function) stub = x64::add_host(&missing_import, text->c_str());
        else stub = reinterpret_cast<uint64_t>(new uint64_t[32]());                          // data that nobody provides: zeros
        NUE_LOGD("ps4", "not implemented: %s", text->c_str());
    }
    return stub;
}

void set_nid_names(const char* (*lookup)(const char* nid)) { Registry& r = registry(); std::lock_guard lock(r.mutex); r.names = lookup; }

void for_each_export(void (*visit)(void*, const char*, const Export&), void* user) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& l : r.libraries) for (const auto& t : l->tables) for (size_t i = 0; i < t.second; ++i) visit(user, l->name.c_str(), t.first[i]);
}

}  // namespace nue::legacy::ps4
