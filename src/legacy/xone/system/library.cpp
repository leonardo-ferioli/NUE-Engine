#include "nue_legacy/xone/library.hpp"

#include "nue/core.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::xone {
namespace {

struct Library { std::string name; std::vector<std::pair<const Export*, size_t>> tables; };
struct Registry {
    std::recursive_mutex mutex;
    std::vector<std::unique_ptr<Library>> libraries;
    std::map<std::string, uint64_t> overrides, stubs;       // "library!name"
};
Registry& registry() { static auto* r = new Registry; return *r; }

std::string lower(const char* text) { std::string s(text); for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
Library* find_library(const std::string& name) { for (auto& l : registry().libraries) if (l->name == name) return l.get(); return nullptr; }

void missing_import(X64Context& c) {
    uint64_t from = 0;
    std::memcpy(&from, reinterpret_cast<const void*>(c.r[RSP]), 8);
    const char* image = bridge::name_of(from);
    uint64_t base = 0;
    for (uint32_t i = 0; i < bridge::tables.image_count; ++i) if (from - bridge::tables.images[i].base < bridge::tables.images[i].size) base = bridge::tables.images[i].base;
    fatal("xone: %s is not implemented (called from %s+%llx)", bridge::name_of(c.r[R11]), *image ? image : "?", static_cast<unsigned long long>(from - base));
}

}  // namespace

void add_library(const char* library, const Export* exports, size_t count) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const std::string name = lower(library);
    Library* l = find_library(name);
    if (!l) { r.libraries.push_back(std::make_unique<Library>()); l = r.libraries.back().get(); l->name = name; }
    for (const auto& t : l->tables) if (t.first == exports) return;
    l->tables.emplace_back(exports, count);
}
bool has_library(const char* library) { Registry& r = registry(); std::lock_guard lock(r.mutex); return find_library(lower(library)) != nullptr; }

template <class Match> static const Export* search(const char* library, Match match) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const Library* l = find_library(lower(library));
    if (!l) return nullptr;
    for (auto t = l->tables.rbegin(); t != l->tables.rend(); ++t) for (size_t i = 0; i < t->second; ++i) if (match(t->first[i])) return &t->first[i];
    return nullptr;
}
const Export* find_export(const char* library, const char* name) { return search(library, [&](const Export& e) { return e.name && std::strcmp(e.name, name) == 0; }); }
const Export* find_export(const char* library, uint16_t ordinal) { return search(library, [&](const Export& e) { return ordinal && e.ordinal == ordinal; }); }

void override_import(const char* library, const char* name, uint64_t address) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    r.overrides[lower(library) + "!" + name] = address;
}

uint64_t resolve_import(const char* library, const char* name, uint16_t ordinal) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const Export* e = name ? find_export(library, name) : find_export(library, ordinal);
    const std::string shown = name ? name : e && e->name ? e->name : "#" + std::to_string(ordinal);
    const std::string key = lower(library) + "!" + shown;
    if (const auto it = r.overrides.find(key); it != r.overrides.end()) return it->second;
    if (e && e->address && e->status != Status::Missing) return e->address();
    auto& stub = r.stubs[key];
    if (!stub) {
        auto* text = new std::string(key);                  // names live as long as the table of functions
        stub = bridge::add_host(&missing_import, text->c_str());
        NUE_LOGD("xone", "not implemented: %s", text->c_str());
    }
    return stub;
}

void for_each_export(void (*visit)(void*, const char*, const Export&), void* user) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& l : r.libraries) for (const auto& t : l->tables) for (size_t i = 0; i < t.second; ++i) visit(user, l->name.c_str(), t.first[i]);
}

}  // namespace nue::legacy::xone
