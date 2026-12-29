// Images bound to each other and to the layer (process.hpp: link_modules).
#include "images.hpp"

#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"
#include "nue_legacy/ps4/loader/linker.hpp"

#include "nue/core.h"

#include <algorithm>
#include <set>

namespace nue::legacy::ps4 {
namespace process {
namespace {

constexpr uint8_t kData = 1, kWeak = 2;

// The numbers are needed by the relocations of every image, so all of them get theirs first. The program's is 1: its code reads its variables at a fixed distance below the
// thread pointer, and the first block is the only one whose distance the console's linker knew.
bool number_storage(const std::vector<Image*>& images, std::string& error) {
    std::vector<Image*> order = images;
    std::stable_partition(order.begin(), order.end(), [](const Image* m) { return m->program; });
    for (Image* m : order) {
        if (!m->tls_bytes || m->tls_module) continue;
        m->tls_module = reserve_tls_image(m->tls_bytes, m->tls_alignment);
        m->tls_offset = tls_offset(m->tls_module);
        if (m->program && m->tls_module != 1)
            return fail(error, *m, "its thread-local storage has to be the first, and it is number %u: link it together with its modules, or before them", m->tls_module);
    }
    return true;
}

uint64_t address_of_import(const Images& all, const loader::Symbol& s) {
    if (const uint64_t address = overridden(s.library, s.nid)) return address;
    Image* provider = nullptr;
    if (const loader::Symbol* found = find_provider(all, s, provider)) return provider->at(found->value);
    if (s.binding == kWeak && !find_export(s.library, s.nid)) return 0;                      // the title looks before it uses it
    return resolve_import(s.library, s.nid, s.type != kData);
}

bool bind_imports(const Images& all, Image& m, std::string& error) {
    loader::Resolver resolver;
    resolver.address = [&](const loader::Symbol& s) { return address_of_import(all, s); };
    resolver.tls = [&](const loader::Symbol& s, loader::TlsPlace& out) {
        Image* provider = nullptr;
        const loader::Symbol* found = find_provider(all, s, provider);
        if (!found || !provider->tls_module) return false;
        out = {provider->tls_module, found->value, provider->tls_offset};
        return true;
    };
    return loader::relocate(m.file, {m.base, m.tls_module, m.tls_offset}, resolver, error);
}

std::vector<uint64_t> functions_at(const Image& m, uint64_t vaddr, uint64_t bytes) {
    std::vector<uint64_t> list;
    for (uint64_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t f = 0;
        if (m.read(m.at(vaddr + i), f) && f && f != ~0ull) list.push_back(f);                // 0 and -1 mark the ends in some files
    }
    return list;
}

// What of a module's data is not zero, for the day the title loads it again.
void keep_data(Image& m) {
    for (const ModuleSegment& s : m.segments) {
        if (!(s.protection & kCpuWrite)) continue;
        const auto* first = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(s.address));
        uint64_t n = s.bytes;
        while (n && !first[n - 1]) --n;
        m.fresh.push_back({s.address, s.bytes, {first, first + n}});
    }
}

bool settle(Image& m, std::string& error) {
    m.init_array = functions_at(m, m.file.init_array, m.file.init_array_bytes);
    m.fini_array = functions_at(m, m.file.fini_array, m.file.fini_array_bytes);
    if (m.tls_module) fill_tls_image(m.tls_module, reinterpret_cast<const void*>(static_cast<uintptr_t>(m.tls)), m.tls_file_bytes);
    if (!m.program && !m.needed) keep_data(m);
    for (const ModuleSegment& s : m.segments)
        if (!protect_pages(s.address / kPage * kPage, (s.address % kPage + s.bytes + kPage - 1) / kPage * kPage, s.protection))
            return fail(error, m, "the pages at %llx cannot be protected", ull(s.address));
    m.linked = true;
    return true;
}

void find_needs(Images& all) {
    static auto* told = new std::set<std::string>;                      // file names nobody has, each in the log once
    for (const auto& m : all.list) {
        m->needs.clear();
        for (const std::string& file : m->file.needed) {
            if (Image* other = named(all, file)) { if (other != m.get()) m->needs.push_back(other); }
            else if (!has_module(file) && told->insert(file).second)
                NUE_LOGW("ps4", "%s needs %s, which is not loaded and which the layer does not have: the title stops when it calls something of it", m->path.c_str(), file.c_str());
        }
    }
    // Never false again: nothing that is loaded goes, and others may be reading it.
    if (all.program) for (Image* m : start_order(*all.program)) if (!m->needed) m->needed = true;
}

void walk(Image& m, std::vector<Image*>& out, std::set<const Image*>& seen) {
    if (!seen.insert(&m).second) return;                                // done, or further up: modules that need each other start in the order they are met
    for (Image* n : m.needs) walk(*n, out, seen);
    out.push_back(&m);
}

}  // namespace

std::vector<Image*> start_order(Image& root) {
    std::vector<Image*> all, out;
    std::set<const Image*> seen;
    walk(root, all, seen);
    seen = {&root};
    for (Image* m : all) if (m != &root && m->file.name == "libc") walk(*m, out, seen);       // before the others, even those that do not say that they need it
    for (Image* m : root.needs) walk(*m, out, seen);
    out.push_back(&root);
    return out;
}

}  // namespace process

bool link_modules(std::string* error) {
    using namespace process;
    Images& all = images();
    std::lock_guard lock(all.mutex);
    std::string first, why;
    const auto broken = [&](Image& m) {                                 // the others go on without it
        m.broken = why;
        NUE_LOGE("ps4", "%s", why.c_str());
        if (first.empty()) first = why;
    };
    std::vector<Image*> fresh;
    for (const auto& m : all.list) if (!m->linked && m->broken.empty()) fresh.push_back(m.get());
    if (all.list.empty()) first = "nothing is loaded";
    if (!number_storage(fresh, why)) broken(*all.program);
    for (Image* m : fresh) if (m->broken.empty() && !bind_imports(all, *m, why)) broken(*m);
    find_needs(all);
    for (Image* m : fresh) if (m->broken.empty() && !settle(*m, why)) broken(*m);
    if (error && !first.empty()) *error = first;
    return first.empty();
}

}  // namespace nue::legacy::ps4
