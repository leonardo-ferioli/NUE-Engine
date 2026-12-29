// The questions of process.hpp: which module is this address in, who is called "libc", what does it export.
#include "images.hpp"

#include "nue_legacy/ps4/bridge/thread.hpp"

#include <algorithm>

namespace nue::legacy::ps4 {
namespace process {
namespace {

// "/app0//sce_module/./libc.prx" and "/app0/sce_module/libc.prx" are one file.
std::string plain_path(std::string_view path) {
    std::vector<std::string_view> parts;
    for (size_t at = 0; at <= path.size();) {
        const size_t end = std::min(path.find('/', at), path.size());
        const std::string_view part = path.substr(at, end - at);
        if (part == ".." && !parts.empty()) parts.pop_back();
        else if (!part.empty() && part != ".") parts.push_back(part);
        at = end + 1;
    }
    std::string out;
    for (const std::string_view p : parts) { if (!out.empty()) out += '/'; out += p; }
    return out;
}
std::string_view file_name(std::string_view path) { return path.substr(path.find_last_of('/') + 1); }       // npos + 1 is 0: all of it
std::string_view stem(std::string_view name) {
    for (const std::string_view end : {".prx", ".sprx"})
        if (name.size() > end.size() && name.substr(name.size() - end.size()) == end) return name.substr(0, name.size() - end.size());
    return name;
}

}  // namespace

Image* named(const Images& all, std::string_view name) {
    const auto find = [&](auto&& matches) -> Image* { for (const auto& m : all.list) if (matches(*m)) return m.get(); return nullptr; };
    if (name.empty()) return nullptr;
    if (name.find('/') != name.npos) {
        const std::string path = plain_path(name);
        if (Image* m = find([&](const Image& i) { return plain_path(i.path) == path; })) return m;
        // what the host program loaded without saying where it is
        return find([&](const Image& i) { return i.path.find('/') == std::string::npos && i.name == file_name(name); });
    }
    if (Image* m = find([&](const Image& i) { return i.name == name; })) return m;
    if (Image* m = find([&](const Image& i) { return stem(i.name) == stem(name); })) return m;
    return find([&](const Image& i) { return i.file.name == stem(name); });
}

}  // namespace process

using process::Image;
using process::Images;
using process::images;

const Module* module_by_handle(int32_t handle) {
    Images& all = images();
    std::lock_guard lock(all.mutex);
    for (const auto& m : all.list) if (m->handle == handle) return m.get();
    return nullptr;
}
const Module* module_at(uint64_t address) {
    Images& all = images();
    std::lock_guard lock(all.mutex);
    for (const auto& m : all.list) if (address - m->base < m->size) return m.get();
    return nullptr;
}
const Module* module_named(std::string_view name) {
    Images& all = images();
    std::lock_guard lock(all.mutex);
    return process::named(all, name);
}
void for_each_module(const std::function<void(const Module&)>& visit) {
    std::vector<const Module*> list;
    {
        Images& all = images();
        std::lock_guard lock(all.mutex);
        if (all.program) list.push_back(all.program);
        for (const auto& m : all.list) if (m.get() != all.program) list.push_back(m.get());
    }
    for (const Module* m : list) visit(*m);                             // it may ask for more
}
uint64_t find_symbol(const Module& module, std::string_view nid) {
    uint32_t storage = 0;
    uint64_t value = 0;
    {
        Images& all = images();
        std::lock_guard lock(all.mutex);
        const Image* m = all.known(module);
        const loader::Symbol* s = m ? process::find_own(all, *m, nid) : nullptr;
        if (!s) return 0;
        if (s->type != 6) return m->at(s->value);
        storage = m->linked ? m->tls_module : 0;
        value = s->value;
    }
    return storage ? reinterpret_cast<uint64_t>(tls_address(storage, value)) : 0;
}

}  // namespace nue::legacy::ps4
