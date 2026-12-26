#include "nue_legacy/xone/loader.hpp"
#include "nue_legacy/xone/library.hpp"
#include "kernel/api.hpp"
#include "loader/modules.hpp"

#include "nue/storage.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace nue::legacy::xone {
namespace {

struct Loaded : Image {
    nue_vm_region region = 0;
    bool thread_calls = true;
    uint32_t exports_rva = 0, exports_size = 0;
};
struct Modules {
    std::recursive_mutex mutex;
    std::vector<std::unique_ptr<Loaded>> images;            // in the order they were loaded, which is the order their entry points run
    std::map<std::string, uint64_t> hosts;                  // the layer's libraries that the title asked for by name
    uint64_t main = 0;
};
Modules& modules() { static auto* m = new Modules; return *m; }

std::string key_of(const char* name) {
    std::string s(name);
    if (const size_t cut = s.find_last_of("\\/"); cut != std::string::npos) s.erase(0, cut + 1);
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    if (s.find('.') == std::string::npos) s += ".dll";
    return s;
}

// Reads of the image in memory, all of them checked: a damaged file must give an error, not a crash.
class View {
public:
    View(uint8_t* base, uint64_t size) : base_(base), size_(size) {}
    bool has(uint64_t rva, uint64_t bytes) const { return rva <= size_ && bytes <= size_ - rva; }
    template <class T> bool get(uint64_t rva, T& out) const { if (!has(rva, sizeof(T))) return false; std::memcpy(&out, base_ + rva, sizeof(T)); return true; }
    template <class T> bool put(uint64_t rva, const T& v) { if (!has(rva, sizeof(T))) return false; std::memcpy(base_ + rva, &v, sizeof(T)); return true; }
    const char* text(uint64_t rva) const {
        for (uint64_t i = rva; i < size_ && i < rva + 4096; ++i) if (!base_[i]) return reinterpret_cast<const char*>(base_ + rva);
        return nullptr;
    }
private:
    uint8_t* base_;
    uint64_t size_;
};

struct Section { char name[8]; uint32_t virtual_size, rva, raw_size, raw, relocations, lines; uint16_t relocation_count, line_count; uint32_t flags; };
static_assert(sizeof(Section) == 40);
struct Directory { uint32_t rva, size; };

uint64_t bind(const char* library, const char* name, uint16_t ordinal);

const char* relocate(View& v, Directory d, uint64_t delta) {
    for (uint64_t at = d.rva, end = uint64_t(d.rva) + d.size; at + 8 <= end;) {
        uint32_t page, bytes;
        if (!v.get(at, page) || !v.get(at + 4, bytes) || bytes < 8 || at + bytes > end) return "bad relocation table";
        for (uint64_t e = at + 8; e + 2 <= at + bytes; e += 2) {
            uint16_t entry;
            if (!v.get(e, entry)) return "bad relocation table";
            const uint64_t rva = uint64_t(page) + (entry & 0xFFF);
            if (entry >> 12 == 0) continue;
            if (entry >> 12 == 10) { uint64_t x; if (!v.get(rva, x)) return "relocation outside the image"; v.put(rva, x + delta); }
            else if (entry >> 12 == 3) { uint32_t x; if (!v.get(rva, x)) return "relocation outside the image"; v.put(rva, uint32_t(x + delta)); }
            else return "relocation of a kind an x86-64 image does not have";
        }
        at += bytes;
    }
    return nullptr;
}

const char* bind_table(View& v, const char* library, uint64_t names, uint64_t addresses) {
    if (!library) return "bad import table";
    for (uint64_t i = 0;; ++i) {
        uint64_t entry;
        if (!v.get(names + i * 8, entry)) return "bad import table";
        if (!entry) return nullptr;
        uint64_t address;
        if (entry >> 63) address = bind(library, nullptr, uint16_t(entry));
        else {
            const char* name = v.text((entry & 0x7FFFFFFF) + 2);
            if (!name) return "bad import name";
            address = bind(library, name, 0);
        }
        if (!v.put(addresses + i * 8, address)) return "bad import table";
    }
}
const char* bind_imports(View& v, Directory imports, Directory delayed) {
    if (imports.rva) for (uint64_t at = imports.rva;; at += 20) {
        uint32_t d[5];
        if (!v.get(at, d)) return "bad import table";
        if (!d[3] || !d[4]) break;
        if (const char* e = bind_table(v, v.text(d[3]), d[0] ? d[0] : d[4], d[4])) return e;
    }
    if (delayed.rva) for (uint64_t at = delayed.rva;; at += 32) {           // bound at once: nothing is gained by waiting
        uint32_t d[8];
        if (!v.get(at, d)) return "bad delayed import table";
        if (!d[1] || !(d[0] & 1)) break;
        if (const char* e = bind_table(v, v.text(d[1]), d[4], d[3])) return e;
    }
    return nullptr;
}

uint64_t export_of(const Loaded& image, const char* name, uint16_t ordinal, int depth = 0) {
    if (!image.exports_rva || depth > 8) return 0;
    View v(reinterpret_cast<uint8_t*>(image.base), image.size);
    struct { uint32_t flags, time, version, name, ordinal_base, functions, names, function_table, name_table, ordinal_table; } e;
    if (!v.get(image.exports_rva, e)) return 0;
    uint32_t index = uint32_t(ordinal) - e.ordinal_base;
    if (name) {
        uint32_t low = 0, high = e.names;
        index = ~0u;
        while (low < high) {
            const uint32_t middle = low + (high - low) / 2;
            uint32_t rva;
            const char* text = v.get(e.name_table + 4ull * middle, rva) ? v.text(rva) : nullptr;
            if (!text) return 0;
            const int order = std::strcmp(name, text);
            if (!order) { uint16_t o; if (v.get(e.ordinal_table + 2ull * middle, o)) index = o; break; }
            if (order < 0) high = middle; else low = middle + 1;
        }
    }
    uint32_t rva;
    if (index >= e.functions || !v.get(e.function_table + 4ull * index, rva) || !rva) return 0;
    if (rva - image.exports_rva < image.exports_size) {     // "Other.Function"
        const char* text = v.text(rva);
        const char* dot = text ? std::strrchr(text, '.') : nullptr;
        if (!dot) return 0;
        const std::string library(text, dot);
        return dot[1] == '#' ? bind(library.c_str(), nullptr, uint16_t(std::atoi(dot + 2))) : bind(library.c_str(), dot + 1, 0);
    }
    return image.base + rva;
}

Loaded* image_named(const std::string& key) { for (auto& i : modules().images) if (key_of(i->name.c_str()) == key) return i.get(); return nullptr; }

uint64_t bind(const char* library, const char* name, uint16_t ordinal) {
    const std::string key = key_of(library);
    if (const Loaded* image = image_named(key)) if (const uint64_t a = export_of(*image, name, ordinal)) return a;
    return resolve_import(key.c_str(), name, ordinal);
}

const char* load(Loaded& image, const uint8_t* file, size_t bytes, const ImageOptions& options) {
    const View f(const_cast<uint8_t*>(file), bytes);
    uint16_t magic, machine, sections, optional_size, characteristics, optional_magic;
    uint32_t nt, signature;
    if (!f.get(0, magic) || magic != 0x5A4D || !f.get(0x3C, nt) || !f.get(nt, signature) || signature != 0x4550) return "not a PE file";
    const uint64_t header = uint64_t(nt) + 4, optional = header + 20;
    if (!f.get(header, machine) || !f.get(header + 2, sections) || !f.get(header + 16, optional_size) || !f.get(header + 18, characteristics) || !f.get(optional, optional_magic)) return "file too short";
    if (machine != 0x8664 || optional_magic != 0x20B) return "not an x86-64 image";
    uint32_t entry, image_size, header_size, directory_count;
    uint64_t preferred, stack;
    if (optional_size < 112 || !f.get(optional + 16, entry) || !f.get(optional + 24, preferred) || !f.get(optional + 56, image_size) || !f.get(optional + 60, header_size)
        || !f.get(optional + 72, stack) || !f.get(optional + 108, directory_count)) return "file too short";
    Directory directories[16] = {};
    for (uint32_t i = 0; i < std::min(directory_count, 16u); ++i) if (optional_size >= 112 + (i + 1) * 8) f.get(optional + 112 + i * 8, directories[i]);
    if (!image_size || image_size > 0x7FFF0000u || header_size > bytes || header_size > image_size) return "bad sizes in the header";

    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = kernel::round_up(image_size, 65536);
    desc.alignment = 65536;
    desc.preferred = reinterpret_cast<const void*>(preferred);
    void* memory = nullptr;
    if (nue_vm_reserve(&desc, &image.region, &memory) != NUE_OK || nue_vm_commit(image.region, 0, desc.size, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) return "no memory for the image";
    kernel::taken_again(memory, desc.size);
    auto* base = static_cast<uint8_t*>(memory);
    image.base = reinterpret_cast<uint64_t>(base);
    image.size = image_size;
    image.entry = entry ? image.base + entry : 0;
    image.stack_reserve = stack;
    image.library = characteristics & 0x2000;
    std::memcpy(base, file, header_size);
    std::vector<Section> list(sections);
    for (uint16_t i = 0; i < sections; ++i) {
        Section& s = list[i];
        if (!f.get(optional + optional_size + i * sizeof(Section), s)) return "bad section table";
        const uint64_t copy = std::min(s.raw_size, s.virtual_size ? s.virtual_size : s.raw_size);
        if (uint64_t(s.rva) + std::max<uint64_t>(copy, s.virtual_size) > desc.size || !f.has(s.raw, copy)) return "a section does not fit in the file or the image";
        if (copy) std::memcpy(base + s.rva, file + s.raw, copy);
    }

    View v(base, image_size);
    if (image.base != preferred) {
        if (characteristics & 1 || !directories[5].rva) return "the image cannot be moved and its address is taken";
        if (const char* e = relocate(v, directories[5], image.base - preferred)) return e;
        v.put(optional + 24, image.base);
    }
    image.exports_rva = directories[0].rva;
    image.exports_size = directories[0].size;
    if (directories[3].rva && v.has(directories[3].rva, directories[3].size)) {
        image.unwind = reinterpret_cast<const RuntimeFunction*>(base + directories[3].rva);
        image.unwind_count = directories[3].size / 12;
    }
    if (const char* e = bind_imports(v, directories[1], directories[13])) return e;

    if (directories[9].rva) {
        struct { uint64_t start, end, index, callbacks; uint32_t zeros, characteristics; } t;
        if (!v.get(directories[9].rva, t) || t.end < t.start || !v.has(t.start - image.base, t.end - t.start) || !v.has(t.index - image.base, 4)) return "bad thread-local storage directory";
        const uint32_t alignment = t.characteristics >> 20 & 15;
        image.tls_index = kernel::add_tls_module(reinterpret_cast<const void*>(t.start), t.end - t.start, t.zeros, alignment ? 1ull << (alignment - 1) : 16);
        v.put(t.index - image.base, image.tls_index);
        if (t.callbacks) for (uint64_t at = t.callbacks - image.base, a = 0; v.get(at, a) && a; at += 8) image.tls_callbacks.push_back(a);
    }
    if (options.image_variable) *options.image_variable = image.base;
    if (options.function_count && !bridge::add_image(options.name, image.base, image.size, options.functions, options.function_count)) return "the table of functions is not sorted, or there are too many images";

    nue_vm_info vm{};
    vm.struct_size = sizeof vm;
    nue_vm_get_info(&vm);
    if (vm.page_size == 4096) {                             // with larger pages two sections can share one: all stays writable
        nue_vm_protect(image.region, 0, kernel::round_up(header_size, 4096), NUE_VM_READ);
        for (const Section& s : list)
            if (!(s.flags & 0x80000000u) && s.virtual_size && !(s.rva & 4095)) nue_vm_protect(image.region, s.rva, kernel::round_up(s.virtual_size, 4096), NUE_VM_READ);
    }
    return nullptr;
}

template <class R> R call_from_host(X64Context& c, uint64_t target, uint64_t image, uint32_t reason, uint64_t reserved) { return call_guest<R>(c, target, image, reason, reserved); }
enum Reason : uint32_t { kProcessAttach = 1, kThreadAttach = 2, kThreadDetach = 3 };
// `Enter`: call_guest from a host function that the guest called; start_guest where nothing of the guest is below (a thread that begins or ends), so that the search
// for an exception's handler stops there.
template <auto Enter, auto EnterEntry> void notify(X64Context& c, const Loaded& image, Reason reason) {
    for (const uint64_t callback : image.tls_callbacks) Enter(c, callback, image.base, uint32_t(reason), uint64_t(0));
    if (image.library && image.entry && (reason == kProcessAttach || image.thread_calls)) {
        const int32_t good = EnterEntry(c, image.entry, image.base, uint32_t(reason), uint64_t(0));
        if (reason == kProcessAttach && !good) fatal("xone: the entry point of %s refused to start", image.name.c_str());
    }
}
std::vector<const Loaded*> in_order() {                     // the libraries, then the program
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    std::vector<const Loaded*> list;
    for (const auto& i : m.images) if (i->library) list.push_back(i.get());
    for (const auto& i : m.images) if (!i->library) list.push_back(i.get());
    return list;
}
void notify_thread(X64Context& c, bool starting) {
    auto list = in_order();
    if (!starting) std::reverse(list.begin(), list.end());
    for (const Loaded* i : list) notify<&start_guest<void, uint64_t, uint32_t, uint64_t>, &start_guest<int32_t, uint64_t, uint32_t, uint64_t>>(c, *i, starting ? kThreadAttach : kThreadDetach);
}

kernel::Handle g_title = 0;
uint32_t title_main(X64Context& c, const Image* program) {
    for (const Loaded* i : in_order()) notify<&call_from_host<void>, &call_from_host<int32_t>>(c, *i, kProcessAttach);
    kernel::set_thread_notification(&notify_thread);
    return call_guest<uint32_t>(c, program->entry);
}

}  // namespace

const Image* load_image(const void* file, size_t bytes, const ImageOptions& options, std::string* error) {
    add_builtin_libraries();
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    auto image = std::make_unique<Loaded>();
    image->name = options.name;
    if (const char* e = load(*image, static_cast<const uint8_t*>(file), bytes, options)) {
        if (error) *error = std::string(options.name) + ": " + e;
        if (image->region && image->tls_index == ~0u) nue_vm_release(image->region);
        return nullptr;
    }
    if (!image->library && !m.main) { m.main = image->base; kernel::set_process_image(image->base); }
    m.images.push_back(std::move(image));
    return m.images.back().get();
}
const Image* load_image_file(const char* path, const ImageOptions& options, std::string* error) {
    void* data = nullptr;
    size_t size = 0;
    const nue_result r = nue_file_load(path, &data, &size);
    if (r < 0) { if (error) *error = std::string(path) + ": " + nue_result_name(r); return nullptr; }
    const Image* image = load_image(data, size, options, error);
    nue_free(data);
    return image;
}

const Image* image_of(uint64_t address) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    for (const auto& i : m.images) if (address - i->base < i->size) return i.get();
    return nullptr;
}
const RuntimeFunction* find_runtime_function(uint64_t address, const Image** out) {
    const Image* image = image_of(address);
    if (out) *out = image;
    if (!image || !image->unwind_count) return nullptr;
    const uint32_t rva = uint32_t(address - image->base);
    const RuntimeFunction* end = image->unwind + image->unwind_count;
    const RuntimeFunction* f = std::upper_bound(image->unwind, end, rva, [](uint32_t a, const RuntimeFunction& b) { return a < b.begin; });
    if (f == image->unwind) return nullptr;
    --f;
    return rva < f->end ? f : nullptr;
}

bool start_title(const Image& program) {
    if (!program.entry || g_title) return false;
    if (program.stack_reserve > configuration().default_stack) { SystemConfig c = configuration(); c.default_stack = program.stack_reserve; configure(c); }
    g_title = kernel::CreateThread(nullptr, 0, host<&title_main>("start of the title"), reinterpret_cast<uint64_t>(&program), 0, nullptr);
    return g_title != 0;
}
bool wait_title(uint32_t milliseconds, int* code) {
    if (!g_title || kernel::WaitForSingleObject(g_title, milliseconds) != 0) return false;
    uint32_t value = 0;
    kernel::GetExitCodeThread(g_title, &value);
    if (code) *code = int(value);
    return true;
}

// ---------------------------------------------------------------------------------------------------- modules by name
uint64_t find_module(const char* name) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    const std::string key = key_of(name);
    if (const Loaded* image = image_named(key)) return image->base;
    if (const auto it = m.hosts.find(key); it != m.hosts.end()) return it->second;
    if (!has_library(key.c_str())) return 0;
    auto* text = new std::string(key);
    return m.hosts[key] = bridge::add_host([](X64Context&) { fatal("xone: a module handle was called as a function"); }, text->c_str());
}
uint64_t main_module() { return modules().main; }
bool is_module(uint64_t module) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    for (const auto& i : m.images) if (i->base == module) return true;
    for (const auto& h : m.hosts) if (h.second == module) return true;
    return false;
}
uint64_t module_export(uint64_t module, const char* name, uint16_t ordinal) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    for (const auto& i : m.images) if (i->base == module) return export_of(*i, name, ordinal);
    for (const auto& h : m.hosts) if (h.second == module) {
        const Export* e = name ? find_export(h.first.c_str(), name) : find_export(h.first.c_str(), ordinal);
        return e && e->status != Status::Missing ? resolve_import(h.first.c_str(), name, ordinal) : 0;
    }
    return 0;
}
std::vector<uint64_t> exports_of_title(const char* name) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    std::vector<uint64_t> found;
    for (const auto& i : m.images) if (const uint64_t a = export_of(*i, name, 0)) found.push_back(a);
    return found;
}
void disable_thread_calls(uint64_t module) {
    Modules& m = modules();
    std::lock_guard lock(m.mutex);
    for (auto& i : m.images) if (i->base == module) i->thread_calls = false;
}

}  // namespace nue::legacy::xone
