// A file of the title becomes an image in the window (process.hpp: load_module).
#include "images.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <span>

namespace nue::legacy::ps4 {
namespace process {

Images& images() { static auto* all = new Images; return *all; }        // threads of the title may outlive main()

bool fail(std::string& error, const Module& module, const char* format, ...) {
    char text[768];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    error = (module.path.empty() ? std::string("the image") : module.path) + ": " + text;
    return false;
}

namespace {

uint64_t whole_pages(uint64_t bytes) { return (bytes + kPage - 1) / kPage * kPage; }

uint32_t protection_of(const loader::Segment& s) {
    uint32_t p = s.type == loader::kRelro || (s.flags & loader::kRead) ? uint32_t(kCpuRead) : 0;
    if (s.type == loader::kRelro) return p;                             // written by the relocations, and never again
    if (s.flags & loader::kWrite) p |= kCpuWrite;
    if (s.flags & loader::kExecute) p |= kCpuExecute;
    return p;
}

bool is_code(const loader::ModuleFile& f, uint64_t vaddr) { const loader::Segment* s = f.segment_at(vaddr); return s && s->flags & loader::kExecute; }

// The recompiled functions must be those of this very file. Their table says nothing of it, but the places where the title is entered are not in the table of another one.
bool check_code(const Images& all, const Image& m, const X64Module& code, std::string& error) {
    const char* name = code.name ? code.name : "";
    const uint32_t count = code.functions && code.function_count && code.image ? *code.function_count : 0;
    if (!count) return fail(error, m, "the recompiled functions given for it (%s) are none", name);
    for (const auto& other : all.list)
        if (other->code && other->code->image == code.image) return fail(error, m, "the recompiled functions given for it (%s) are those of %s", name, other->path.c_str());
    for (uint32_t i = 1; i < count; ++i)
        if (code.functions[i].rva <= code.functions[i - 1].rva) return fail(error, m, "the recompiled functions given for it (%s) are not in order", name);
    const auto wrong = [&](const char* what, uint64_t rva) {
        return fail(error, m, "the recompiled functions given for it (%s) are of another file, or of another version of this one: %s, at +%llx, is not among them",
                    name, what, ull(rva));
    };
    if (code.functions[count - 1].rva >= m.file.extent)
        return fail(error, m, "the recompiled functions given for it (%s) are of another file: one is at +%x, and the image ends at +%llx",
                    name, code.functions[count - 1].rva, ull(m.file.extent));
    const auto there = [&](uint64_t vaddr) {
        const uint64_t rva = vaddr - m.file.lowest;
        const X64Entry* end = code.functions + count;
        const X64Entry* e = std::lower_bound(code.functions, end, rva, [](const X64Entry& a, uint64_t v) { return a.rva < v; });
        return e != end && e->rva == rva;
    };
    if (m.program && !there(m.file.entry)) return wrong("its entry point", m.file.entry - m.file.lowest);
    if (m.init && !there(m.file.init)) return wrong("its start (DT_INIT)", m.file.init - m.file.lowest);
    if (m.fini && !there(m.file.fini)) return wrong("its end (DT_FINI)", m.file.fini - m.file.lowest);
    if (m.program || m.init || m.fini) return true;
    const loader::Symbol* some = nullptr;
    for (const loader::Symbol& s : m.file.symbols) {
        if (!s.defined || s.binding == 0 || s.type != 2 || !is_code(m.file, s.value)) continue;
        if (there(s.value)) return true;
        some = &s;
    }
    return !some || wrong("the last function that it exports", some->value - m.file.lowest);         // nor any other
}

// What the file says, before the image has a place.
bool read(Image& m, std::span<const uint8_t> bytes, std::string& error) {
    if (!loader::parse_module(bytes, m.path.c_str(), m.file, error)) return false;
    const loader::ModuleFile& f = m.file;
    m.name = m.path.substr(m.path.find_last_of('/') + 1);               // all of it without one
    if (m.name.empty()) m.name = f.name.empty() ? "image" : f.name;
    m.program = f.program();
    m.size = f.extent;
    m.sdk_version = f.sdk_version;
    std::copy(std::begin(f.fingerprint), std::end(f.fingerprint), m.fingerprint);
    if (f.tls_memory_bytes) {
        if (f.tls_alignment > kMaxTlsAlignment)
            return fail(error, m, "its thread-local storage is aligned to %llu bytes, and at most %llu are possible", ull(f.tls_alignment), ull(kMaxTlsAlignment));
        if (f.tls_file_bytes && !f.segment_at(f.tls, f.tls_file_bytes)) return fail(error, m, "the first values of its thread-local storage are outside the image");
    }
    return true;
}

bool place(Image& m, std::string& error) {
    const loader::ModuleFile& f = m.file;
    m.base = reserve_range(f.fixed() ? f.lowest : 0, f.extent, kPage, f.fixed());
    if (!m.base && f.fixed())
        return fail(error, m, "it only works at 0x%llx, where it was linked, and the %llu KiB from there are not free in this process", ull(f.lowest), ull(f.extent >> 10));
    if (!m.base) return fail(error, m, "there is no address space for its %llu KiB", ull(f.extent >> 10));
    if (commit_pages(m.base, f.extent, kCpuRead | kCpuWrite)) return true;
    release_range(m.base, f.extent);
    m.base = 0;
    return fail(error, m, "there is no memory for its %llu KiB", ull(f.extent >> 10));
}

// The addresses, now that it has one, and nothing between the segments.
void describe(Image& m) {
    const loader::ModuleFile& f = m.file;
    const auto optional = [&](uint64_t vaddr) { return vaddr ? m.at(vaddr) : 0; };
    m.entry = m.program ? m.at(f.entry) : 0;
    m.init = f.has_init && is_code(f, f.init) ? m.at(f.init) : 0;
    m.fini = f.has_fini && is_code(f, f.fini) ? m.at(f.fini) : 0;
    m.process_param = optional(f.process_param);
    m.module_param = optional(f.module_param);
    if (f.eh_frame_header_bytes) { m.eh_frame_hdr = m.at(f.eh_frame_header); m.eh_frame_hdr_bytes = f.eh_frame_header_bytes; }
    if (f.tls_memory_bytes) {
        m.tls = m.at(f.tls);
        m.tls_file_bytes = f.tls_file_bytes;
        m.tls_bytes = f.tls_memory_bytes;
        m.tls_alignment = std::max<uint64_t>(f.tls_alignment, 1);
    }
    for (const loader::Segment& s : f.segments) if (s.loadable()) m.segments.push_back({m.at(s.vaddr), s.memory_bytes, protection_of(s)});
}
void drop_gaps(const Image& m) {
    std::vector<ModuleSegment> sorted = m.segments;
    std::sort(sorted.begin(), sorted.end(), [](const ModuleSegment& a, const ModuleSegment& b) { return a.address < b.address; });
    uint64_t at = m.base;
    for (const ModuleSegment& s : sorted) {
        const uint64_t first = s.address / kPage * kPage;
        if (first > at) decommit_pages(at, first - at);
        at = std::max(at, whole_pages(s.address + s.bytes));
    }
    if (at < m.base + m.size) decommit_pages(at, m.base + m.size - at);
}

bool load(Images& all, Image& m, std::span<const uint8_t> bytes, std::string& error) {
    if (!read(m, bytes, error)) return false;
    if (m.program && all.program) return fail(error, m, "it is a program, and %s is loaded already", all.program->path.c_str());
    for (const auto& other : all.list) if (!m.path.empty() && other->path == m.path) return fail(error, m, "it is loaded already");
    if (!place(m, error)) return false;
    const auto give_up = [&] { release_range(m.base, m.size); return false; };
    describe(m);
    if (m.code && !check_code(all, m, *m.code, error)) return give_up();
    if (!loader::copy_image(bytes, m.file, m.base)) { fail(error, m, "the file is shorter than it says"); return give_up(); }
    if (!find_unwind(m)) NUE_LOGW("ps4", "%s: its unwind data was not found: an exception that has to pass through it ends the title", m.path.c_str());
    drop_gaps(m);
    if (!m.code) return true;
    if (!x64::add_image(m.name.c_str(), m.base, m.size, m.code->functions, *m.code->function_count)) {
        fail(error, m, "more than %u images", x64::kMaxImages);
        return give_up();
    }
    *m.code->image = m.base;
    x64::register_module(*m.code, m.size);
    return true;
}

}  // namespace
}  // namespace process

const Module* load_module(const void* file, size_t bytes, const ModuleOptions& options, std::string* error) {
    using namespace process;
    Images& all = images();
    auto m = std::make_unique<Image>();
    m->path = options.path ? options.path : "";
    m->code = options.code;
    std::string why;
    std::lock_guard lock(all.mutex);
    if (!load(all, *m, {static_cast<const uint8_t*>(file), file ? bytes : 0}, why)) {
        NUE_LOGE("ps4", "%s", why.c_str());
        if (error) *error = why;
        return nullptr;
    }
    if (m->program) all.program = m.get();
    else for (const auto& other : all.list) if (!other->program) m->handle = std::max(m->handle, other->handle);
    if (!m->program) ++m->handle;
    add_exports(all, *m);
    all.list.push_back(std::move(m));
    const Image& done = *all.list.back();
    NUE_LOGI("ps4", "%s at %llx, %llu KiB%s", done.path.c_str(), ull(done.base), ull(done.size >> 10), done.code ? "" : ", without code");
    return &done;
}

}  // namespace nue::legacy::ps4
