#include "cxx/types.hpp"
#include "nue_legacy/xone/exceptions.hpp"

#include <map>
#include <mutex>
#include <string>

namespace nue::legacy::xone::cxx {
namespace {
std::mutex g_mutex;
template <class T> T* table(size_t count = 1) { return static_cast<T*>(bridge::types_memory(sizeof(T) * count)); }
}  // namespace

uint32_t relative(uint64_t p) { return p ? uint32_t(p - bridge::types_image()) : 0; }
uint32_t relative(const void* p) { return relative(reinterpret_cast<uint64_t>(p)); }

const TypeInfo* type(const char* raw) {
    static auto* known = new std::map<std::string, TypeInfo*>;
    std::lock_guard lock(g_mutex);
    TypeInfo*& t = (*known)[raw];
    if (!t) {
        const size_t n = std::strlen(raw) + 1;
        t = new (bridge::types_memory(offsetof(TypeInfo, raw) + n)) TypeInfo{};
        std::memcpy(t->raw, raw, n);
    }
    return t;
}

const Locator* locator(std::initializer_list<BaseAt> list, uint32_t offset) {
    auto* l = table<Locator>();
    auto* h = table<Hierarchy>();
    auto* order = table<uint32_t>(list.size());
    auto* bases = table<Base>(list.size());
    const uint32_t count = uint32_t(list.size());
    uint32_t i = 0;
    for (const BaseAt& b : list) {
        bases[i] = {relative(type(b.raw)), i ? 0 : count - 1, b.offset, -1, 0, 0};
        order[i] = relative(&bases[i]);
        ++i;
    }
    *h = {0, 0, count, relative(order)};
    *l = {1, offset, 0, relative(type(list.begin()->raw)), relative(h), relative(l)};
    return l;
}
const uint64_t* functions(const Locator* locator, std::initializer_list<uint64_t> list) {
    auto* t = table<uint64_t>(list.size() + 1);
    t[0] = reinterpret_cast<uint64_t>(locator);
    size_t i = 1;
    for (const uint64_t f : list) t[i++] = f;
    return t + 1;
}

const ThrowInfo* throw_info(uint32_t attributes, uint64_t destructor, const CatchAs* list, uint32_t count) {
    auto* info = table<ThrowInfo>();
    auto* types = table<uint32_t>(count + 1);
    types[0] = count;
    for (uint32_t i = 0; i < count; ++i) {
        auto* t = table<Catchable>();
        *t = {list[i].properties, relative(type(list[i].raw)), list[i].offset, -1, 0, list[i].size, relative(list[i].copy)};
        types[i + 1] = relative(t);
    }
    *info = {attributes, relative(destructor), 0, relative(types)};
    return info;
}

void raise(X64Context& c, const void* object, const ThrowInfo* info) {
    const auto* types = reinterpret_cast<const uint32_t*>(bridge::types_image() + info->types);
    const auto* first = reinterpret_cast<const Catchable*>(bridge::types_image() + types[1]);
    const char* name = reinterpret_cast<const TypeInfo*>(bridge::types_image() + first->type)->raw;
    if (!exception_hooks().throw_cxx) fatal("xone: a library function threw %s and the host program gave no way to do it (set_exception_hooks)", name);
    exception_hooks().throw_cxx(c, reinterpret_cast<uint64_t>(object), reinterpret_cast<uint64_t>(info));
    fatal("xone: the host program came back from a throw of %s", name);
}
}  // namespace nue::legacy::xone::cxx
