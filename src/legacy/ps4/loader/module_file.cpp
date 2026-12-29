// An executable read (nue_legacy/ps4/loader/module_file.hpp): the steps are in container.cpp, segments.cpp, dynamic.cpp and symbols.cpp. And its segments written to memory.
#include "parts.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::ps4::loader {

const Segment* ModuleFile::segment_at(uint64_t vaddr, uint64_t bytes) const {
    for (const Segment& s : segments) if (s.loadable() && s.has(vaddr, bytes)) return &s;
    return nullptr;
}

bool parse_module(std::span<const uint8_t> file, const char* path, ModuleFile& out, std::string& error) {
    out = {};
    Container c;
    ModuleFile m;
    Tables tables;
    m.path = path ? path : "";
    if (!open_container(file, path, c, error) || !read_segments(c, m, error) || !read_dynamic(c, m, tables, error) || !read_symbols(c, tables, m, error) ||
        !read_relocations(c, tables, m, error))
        return false;
    out = std::move(m);
    return true;
}

uint64_t file_position(std::span<const uint8_t> file, uint64_t elf_offset) {
    Container c;
    std::string error;
    return open_container(file, nullptr, c, error) ? c.locate(elf_offset, 1) : kNowhere;
}

bool copy_image(std::span<const uint8_t> file, const ModuleFile& module, uint64_t base) {
    Container c;
    std::string error;
    if (!base || !open_container(file, nullptr, c, error)) return false;
    struct Part { uint64_t at, file, file_bytes, memory_bytes; };
    std::vector<Part> parts;
    for (const Segment& s : module.segments) {         // all of it is known to be there before anything is written
        if (!s.loadable()) continue;
        const uint64_t at = s.vaddr - module.lowest;
        if (s.vaddr < module.lowest || at > module.extent || s.memory_bytes > module.extent - at || s.file_bytes > s.memory_bytes) return false;
        const uint64_t from = s.file_bytes ? c.locate(s.file_offset, s.file_bytes) : 0;
        if (from == kNowhere) return false;
        parts.push_back({at, from, s.file_bytes, s.memory_bytes});
    }
    std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.at < b.at; });
    auto* image = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(base));
    uint64_t done = 0;
    const auto zero = [&](uint64_t from, uint64_t to) { if (to > from) std::memset(image + from, 0, static_cast<size_t>(to - from)); };
    for (const Part& p : parts) {
        zero(done, p.at);
        if (p.file_bytes) std::memcpy(image + p.at, file.data() + p.file, static_cast<size_t>(p.file_bytes));
        zero(p.at + p.file_bytes, p.at + p.memory_bytes);
        done = std::max(done, p.at + p.memory_bytes);
    }
    zero(done, module.extent);
    return true;
}

}  // namespace nue::legacy::ps4::loader
