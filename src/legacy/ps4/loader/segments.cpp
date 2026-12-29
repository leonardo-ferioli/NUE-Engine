// The program headers of an executable (parts.hpp): what is loaded and where, and the places that a header of their own names.
#include "parts.hpp"

#include <algorithm>

namespace nue::legacy::ps4::loader {
namespace {

constexpr uint64_t kLargestSegment = 0x7FFFFFFF;       // the console refuses larger ones too
constexpr uint64_t kParamsUsed = 0x18;                 // of both kinds of parameters: the size, the mark, a count or version, the SDK's version
constexpr uint64_t kSdkVersionAt = 16;

bool read_table(const Container& c, ModuleFile& m, std::string& error) {
    std::vector<const Segment*> loaded;
    m.segments.reserve(c.headers.size());
    for (size_t i = 0; i < c.headers.size(); ++i) {
        const ProgramHeader& h = c.headers[i];
        m.segments.push_back({static_cast<SegmentType>(h.type), h.flags, h.offset, h.vaddr, h.file_bytes, h.memory_bytes, h.alignment});
        const Segment& s = m.segments.back();
        if (h.type == kLoad || h.type == kRelro || h.type == kTls || h.type == kDynamic || h.type == kEhFrameHeader) {
            if (h.memory_bytes > kLargestSegment) return fail(error, c.name, "segment %zu has 0x%llx bytes: no segment is that large", i, ull(h.memory_bytes));
            if (h.file_bytes > h.memory_bytes) return fail(error, c.name, "segment %zu has more bytes in the file (0x%llx) than in memory (0x%llx)", i, ull(h.file_bytes), ull(h.memory_bytes));
        }
        if (!s.loadable()) continue;
        if (h.vaddr % kImagePage) return fail(error, c.name, "segment %zu starts at 0x%llx, inside a page", i, ull(h.vaddr));
        if (h.vaddr > ~0ull - kLargestSegment - kImagePage) return fail(error, c.name, "segment %zu at 0x%llx goes beyond the end of the address space", i, ull(h.vaddr));
        if (h.file_bytes && c.locate(h.offset, h.file_bytes) == kNowhere) return fail(error, c.name, "the file does not have all of segment %zu: it is cut or damaged", i);
        loaded.push_back(&s);
    }
    if (loaded.empty()) return fail(error, c.name, "nothing in it is loaded");
    std::sort(loaded.begin(), loaded.end(), [](const Segment* a, const Segment* b) { return a->vaddr < b->vaddr; });
    for (size_t i = 1; i < loaded.size(); ++i)
        if (loaded[i]->vaddr - loaded[i - 1]->vaddr < loaded[i - 1]->memory_bytes)
            return fail(error, c.name, "the segments at 0x%llx and 0x%llx overlap", ull(loaded[i - 1]->vaddr), ull(loaded[i]->vaddr));
    m.lowest = loaded.front()->vaddr;
    m.extent = (loaded.back()->vaddr + loaded.back()->memory_bytes + kImagePage - 1) / kImagePage * kImagePage - m.lowest;
    return true;
}

bool read_thread_local(const Container& c, ModuleFile& m, const ProgramHeader& h, std::string& error) {
    if (!h.memory_bytes) return true;                  // some tools write an empty one
    const uint64_t alignment = h.alignment ? h.alignment : 1;
    if (alignment & (alignment - 1) || alignment > kImagePage) return fail(error, c.name, "thread-local storage aligned to 0x%llx", ull(h.alignment));
    if (h.file_bytes && !m.segment_at(h.vaddr, h.file_bytes)) return fail(error, c.name, "the template of its thread-local storage, at 0x%llx, is outside its segments", ull(h.vaddr));
    m.tls = h.vaddr;
    m.tls_file_bytes = h.file_bytes;
    m.tls_memory_bytes = h.memory_bytes;
    m.tls_alignment = alignment;
    return true;
}

}  // namespace

bool read_initialised(const Container& c, const ModuleFile& m, uint64_t vaddr, void* out, uint64_t bytes) {
    const Segment* s = m.segment_at(vaddr, bytes);
    if (!s) return false;
    std::memset(out, 0, static_cast<size_t>(bytes));
    const uint64_t within = vaddr - s->vaddr, there = within < s->file_bytes ? std::min(bytes, s->file_bytes - within) : 0;
    if (!there) return true;
    const uint64_t at = c.locate(s->file_offset + within, there);
    if (at == kNowhere) return false;
    std::memcpy(out, c.file.data.data() + at, static_cast<size_t>(there));
    return true;
}

bool read_segments(const Container& c, ModuleFile& m, std::string& error) {
    m.type = static_cast<FileType>(c.header.type);
    m.entry = c.header.entry;
    if (!read_table(c, m, error)) return false;
    for (const ProgramHeader& h : c.headers) {
        if (h.type == kTls) {
            if (!read_thread_local(c, m, h, error)) return false;
        } else if ((h.type == kProcessParam || h.type == kModuleParam) && (h.vaddr || h.file_bytes)) {
            const bool process = h.type == kProcessParam;
            uint8_t used[kParamsUsed];
            if (!read_initialised(c, m, h.vaddr, used, sizeof used))
                return fail(error, c.name, "its %s parameters, at 0x%llx, are outside its segments", process ? "process" : "module", ull(h.vaddr));
            (process ? m.process_param : m.module_param) = h.vaddr;
            uint32_t mark, sdk;
            std::memcpy(&mark, used + 8, 4);
            std::memcpy(&sdk, used + kSdkVersionAt, 4);
            if (mark == (process ? kProcessParamMagic : kModuleParamMagic) && (process || !m.sdk_version)) m.sdk_version = sdk;       // the program's own word wins
        } else if (h.type == kEhFrameHeader && h.memory_bytes) {
            if (!m.segment_at(h.vaddr, h.memory_bytes)) return fail(error, c.name, "its unwind data, at 0x%llx, is outside its segments", ull(h.vaddr));
            m.eh_frame_header = h.vaddr;
            m.eh_frame_header_bytes = h.memory_bytes;
        }
    }
    if (m.program()) {
        const Segment* s = m.segment_at(m.entry);
        if (!s || !(s->flags & kExecute)) return fail(error, c.name, "its entry point 0x%llx is not in its code", ull(m.entry));
    }
    return true;
}

}  // namespace nue::legacy::ps4::loader
