// The bookkeeping of checked iterators (_Container_base12), which the release library does not do: it only keeps the containers' own word right; and the locks.
#include "stl/stl.hpp"

#include <iterator>
#include <mutex>

namespace nue::legacy::xone::stl {
namespace {
struct Proxy;
struct Container { Proxy* proxy; };
struct Proxy { Container* container; void* iterators; };

struct Lockit { int32_t kind; };                                // _Lockit: 0 locales, 1 allocation, 2 streams, 3 debugging
std::recursive_mutex& lock_of(int32_t kind) { static auto* all = new std::recursive_mutex[4]; return all[uint32_t(kind) < 4 ? kind : 0]; }
Lockit* lock(Lockit* l, int32_t kind) { l->kind = kind; lock_of(kind).lock(); return l; }
void unlock(Lockit* l) { lock_of(l->kind).unlock(); }

Container* construct(Container* c) { c->proxy = nullptr; return c; }
void exchange(Container* a, Container* b) {
    std::lock_guard guard(lock_of(3));
    std::swap(a->proxy, b->proxy);
    if (a->proxy) a->proxy->container = a;
    if (b->proxy) b->proxy->container = b;
}
void nothing(void*) {}
void nothing_with(void*, void*) {}
const Export kExports[] = {
    NUE_STL("??0_Lockit@std@@QEAA@H@Z", lock), NUE_STL("??1_Lockit@std@@QEAA@XZ", unlock), NUE_STL("??0_Container_base12@std@@QEAA@XZ", construct), NUE_STL("??1_Container_base12@std@@QEAA@XZ", nothing),
    NUE_STL("?_Orphan_all@_Container_base12@std@@QEAAXXZ", nothing), NUE_STL("?_Swap_all@_Container_base12@std@@QEAAXAEAU12@@Z", exchange), NUE_STL("?_Orphan_all@_Container_base0@std@@QEAAXXZ", nothing),
    NUE_STL("?_Swap_all@_Container_base0@std@@QEAAXAEAU12@@Z", nothing_with),
};
}  // namespace
void add_containers() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
