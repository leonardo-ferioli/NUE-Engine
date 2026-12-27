// The executable in the memory of the running console, as the kernel puts it there.
#include "nue_legacy/xbox/loader/kernel_exports.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_legacy/xbox/memory_map.hpp"
#include "reader.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::loader {
namespace {
uint32_t get(const uint8_t* base, uint32_t address) { uint32_t v; std::memcpy(&v, base + address, 4); return v; }
void put(uint8_t* base, uint32_t address, uint32_t v) { std::memcpy(base + address, &v, 4); }
void count(uint8_t* base, uint32_t address, int by) {
    if (!address) return;
    uint16_t v;
    std::memcpy(&v, base + address, 2);
    v = uint16_t(v + by);
    std::memcpy(base + address, &v, 2);
}
constexpr uint32_t kReferenceCount = 0x18;      // in a section's header
}  // namespace

bool Image::load(std::span<const uint8_t> file, const Target& target, Image& image, std::string* error) {
    if (!parse(file, image.xbe_, error)) return false;
    const Xbe& x = image.xbe_;
    if (!tls_at_start(x)) return fail(error, "its TLS directory names a section that is not loaded at the start");
    image.file_ = file;
    image.base_ = target.base;
    if (!target.map(x.base, (x.image_size + kPage - 1) & ~(kPage - 1))) return fail(error, "no memory for the image");
    std::memcpy(target.base + x.base, file.data(), x.headers_size);
    for (const XbeSection& s : x.sections) put(target.base, s.header + kReferenceCount, 0);
    for (const XbeSection& s : x.sections) if (s.flags & kSectionPreload) image.load_section(s.header);
    for (size_t n = 0; n < x.imports.size(); ++n) put(target.base, x.imports_address + uint32_t(4 * n), target.resolve(x.imports[n]));
    return true;
}

uint64_t Image::code_hash() const {
    std::vector<const XbeSection*> code;
    for (const XbeSection& s : xbe_.sections) if (s.flags & kSectionExecutable) code.push_back(&s);
    std::sort(code.begin(), code.end(), [](const XbeSection* a, const XbeSection* b) { return a->address < b->address; });
    uint64_t h = 0;
    for (const XbeSection* s : code) h = x86::code_hash(h, file_.subspan(s->file_offset, s->file_size));
    return h;
}

const XbeSection* Image::find(uint32_t header) const {
    for (const XbeSection& s : xbe_.sections) if (s.header == header) return &s;
    return nullptr;
}
bool Image::loaded(const XbeSection& s) const { return get(base_, s.header + kReferenceCount) != 0; }

// The kernel gives a section new pages, which are zero, and shares the first and the last with whoever has them already. Only those two can hold anything of others.
void Image::copy(const XbeSection& s) const {
    if (s.size == 0) return;
    const uint32_t first = s.address & ~(kPage - 1), last = (s.address + s.size - 1) & ~(kPage - 1);
    for (const uint32_t page : {first, last}) {
        const auto in_page = [&](uint32_t address, uint32_t size) { return size && address < page + kPage && address + size > page; };
        bool shared = in_page(xbe_.base, xbe_.headers_size);
        for (const XbeSection& other : xbe_.sections) shared = shared || (loaded(other) && in_page(other.address, other.size));
        if (!shared) std::memset(base_ + page, 0, kPage);
    }
    std::memcpy(base_ + s.address, file_.data() + s.file_offset, s.file_size);
    std::memset(base_ + s.address + s.file_size, 0, s.size - s.file_size);
}
NtStatus Image::load_section(uint32_t header) {
    const XbeSection* s = find(header);
    if (!s) return kStatusInvalidParameter;
    const uint32_t references = get(base_, header + kReferenceCount);
    if (references == 0) {
        copy(*s);
        count(base_, s->head_count, 1);
        count(base_, s->tail_count, 1);
    }
    put(base_, header + kReferenceCount, references + 1);
    return kStatusSuccess;
}
NtStatus Image::unload_section(uint32_t header) {
    const XbeSection* s = find(header);
    const uint32_t references = s ? get(base_, header + kReferenceCount) : 0;
    if (references == 0) return kStatusInvalidParameter;
    put(base_, header + kReferenceCount, references - 1);
    if (references == 1) { count(base_, s->head_count, -1); count(base_, s->tail_count, -1); }     // the bytes stay: a known title reads them afterwards
    return kStatusSuccess;
}

}  // namespace nue::legacy::xbox::loader
