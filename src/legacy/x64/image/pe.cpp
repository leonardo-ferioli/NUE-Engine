// PE32+ images: sections, relocations, imports by name and by ordinal (delay-loaded ones too), exports, thread-local storage callbacks (image.h).
//
// The file is mapped as Windows maps it, for the address it was linked for: nothing is relocated and no import is bound. Every number of the file is checked
// before it is used: a damaged file is an error that says what is wrong and where. The functions come last, from .pdata (pdata.cpp).
#include "pe.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <new>
#include <utility>

namespace nue::x64recomp {
namespace {

enum Directory : uint32_t { kExports = 0, kImports = 1, kFunctions = 3, kRelocations = 5, kThreadLocal = 9, kDelayedImports = 13, kDirectories = 16 };
struct DirectoryEntry { uint32_t rva = 0, size = 0; };
struct SectionHeader { char name[8]; uint32_t virtual_size, rva, raw_size, raw, relocations, lines; uint16_t relocation_count, line_count; uint32_t flags; };
static_assert(sizeof(SectionHeader) == 40);
struct ExportTable { uint32_t flags, time, version, name, ordinal_base, functions, names, function_table, name_table, ordinal_table; };
static_assert(sizeof(ExportTable) == 40);
struct ImportedLibrary { uint32_t names, time, forwarder, library, slots; };
static_assert(sizeof(ImportedLibrary) == 20);
struct DelayedLibrary { uint32_t attributes, library, module, slots, names, bound, unload, time; };
static_assert(sizeof(DelayedLibrary) == 32);
struct ThreadLocal { uint64_t start, end, index, callbacks; uint32_t zeros, characteristics; };
static_assert(sizeof(ThreadLocal) == 40);

constexpr uint64_t kPage = 4096;
constexpr uint64_t kLongestName = 4096;                      // Microsoft's compiler makes no longer ones
uint64_t round_up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }
uint64_t bytes_of(const SectionHeader& s) { return s.virtual_size ? s.virtual_size : s.raw_size; }

class Reader {
public:
    Reader(const std::vector<uint8_t>& file, Image& image, std::string& error) : file_(file), image_(image), error_(error) {}

    bool run() {
        if (!headers() || !exports() || !imports() || !delayed_imports()) return false;
        std::sort(image_.imports.begin(), image_.imports.end(), [](const Import& a, const Import& b) { return a.slot < b.slot; });
        for (size_t i = 1; i < image_.imports.size(); ++i)
            if (image_.imports[i].slot < image_.imports[i - 1].slot + 8) return bad("two imports share a slot", image_.imports[i].slot);
        if (!relocations() || !thread_local_storage()) return false;
        if (entry_ && !image_.executable(entry_)) return bad("the entry point is not in the code", entry_);
        if (entry_) image_.entry = entry_;
        const DirectoryEntry d = directories_[kFunctions];
        return !d.rva || !d.size || read_pdata(image_, d.rva, d.size, error_);
    }

private:
    bool bad(const char* what, uint64_t rva = kNone) { return damaged(error_, what, rva); }

    template <class T> bool get(uint64_t at, T& out) const {                             // from the file; Image::read is from the image
        if (at > file_.size() || sizeof(T) > file_.size() - at) return false;
        std::memcpy(&out, file_.data() + at, sizeof(T));
        return true;
    }
    bool text(uint64_t rva, std::string& out) const {
        const uint64_t end = std::min<uint64_t>(image_.memory.size(), rva + kLongestName + 1);
        for (uint64_t i = rva; i < end; ++i)
            if (!image_.memory[i]) { out.assign(reinterpret_cast<const char*>(image_.memory.data() + rva), i - rva); return true; }
        return false;
    }

    bool headers() {
        uint16_t dos = 0, machine = 0, count = 0, optional_size = 0, characteristics = 0, magic = 0;
        uint32_t nt = 0, signature = 0, alignment = 0, image_size = 0, header_size = 0, directory_count = 0;
        if (!get(0, dos) || dos != 0x5A4D || !get(0x3C, nt) || !get(nt, signature) || signature != 0x4550) return bad("not a PE file");
        const uint64_t header = uint64_t(nt) + 4, optional = header + 20;
        if (!get(header, machine) || !get(header + 2, count) || !get(header + 16, optional_size) || !get(header + 18, characteristics) || !get(optional, magic))
            return bad("the file ends in its headers");
        if (machine != 0x8664) return bad(machine == 0x14C ? "an image for 32-bit x86 processors, not for x86-64" : "not an image for x86-64 processors");
        if (magic != 0x20B || optional_size < 112) return bad("the optional header is not the one of a 64-bit image (PE32+)");
        if (!get(optional + 16, entry_) || !get(optional + 24, image_.preferred_base) || !get(optional + 32, alignment) || !get(optional + 56, image_size)
            || !get(optional + 60, header_size) || !get(optional + 108, directory_count)) return bad("the file ends in its headers");
        for (uint32_t i = 0; i < std::min<uint32_t>(directory_count, kDirectories); ++i)
            if (optional_size >= 112 + (i + 1) * 8 && !get(optional + 112 + i * 8, directories_[i])) return bad("the file ends in its headers");
        image_.format = ImageFormat::Pe;
        image_.abi = Abi::Win64;
        image_.relocatable = !(characteristics & 1);

        std::vector<SectionHeader> list(count);
        for (uint16_t i = 0; i < count; ++i)
            if (!get(optional + optional_size + i * sizeof(SectionHeader), list[i])) return bad("the file ends in its table of sections");
        std::erase_if(list, [](const SectionHeader& s) { return !bytes_of(s); });
        std::sort(list.begin(), list.end(), [](const SectionHeader& a, const SectionHeader& b) { return a.rva < b.rva; });
        return map(list, alignment, image_size, header_size);
    }

    bool map(const std::vector<SectionHeader>& list, uint32_t alignment, uint32_t image_size, uint32_t header_size) {
        if (!alignment || alignment & (alignment - 1)) return bad("the alignment of the sections is not a power of two");
        if (header_size > file_.size() || header_size > image_size) return bad("the size of the headers is wrong");
        uint64_t reach = header_size;
        for (const SectionHeader& s : list) {
            if (s.rva < reach) return bad("two sections overlap, or one overlaps the headers", s.rva);
            reach = s.rva + bytes_of(s);
            if (reach > image_size) return bad("a section is longer than the image", s.rva);
        }
        if (list.empty()) return bad("the image has no sections");
        // Only what the sections reach, which in a sound file is all of image_size: a damaged size must not ask for gigabytes.
        try { image_.memory.assign(std::min<uint64_t>(round_up(reach, alignment), image_size), 0); }
        catch (const std::bad_alloc&) { return bad("no memory for an image of this size"); }
        std::memcpy(image_.memory.data(), file_.data(), header_size);

        for (size_t i = 0; i < list.size(); ++i) {
            const SectionHeader& s = list[i];
            const uint64_t size = bytes_of(s);
            // Windows maps whole pages, so what the file has behind the end of the section shows up to the end of its last page.
            const uint64_t limit = (i + 1 < list.size() ? uint64_t(list[i + 1].rva) : image_.memory.size()) - s.rva;
            const uint64_t from = alignment >= kPage ? s.raw & ~uint64_t(511) : s.raw;
            const uint64_t bytes = s.raw ? std::min({uint64_t(s.raw_size), round_up(size, kPage), limit}) : 0;
            if (from > file_.size() || bytes > file_.size() - from) return bad("the file ends in the data of a section", s.rva);
            if (bytes) std::memcpy(image_.memory.data() + s.rva, file_.data() + from, bytes);
            const auto flag = [&](uint32_t bit) { return (s.flags & bit) != 0; };
            const std::string name(s.name, std::find(s.name, s.name + 8, '\0'));
            image_.sections.push_back({name, s.rva, size, flag(0x40000000), flag(0x80000000), flag(0x20000000)});
        }
        return true;
    }

    // A name, or "#7" for one that only has an ordinal. "Name=Other.Function" (as a .def file writes it) with no address: another library has it, and there is
    // no code here.
    bool exports() {
        const DirectoryEntry d = directories_[kExports];
        if (!d.rva) return true;
        ExportTable t;
        if (!image_.read(d.rva, t)) return bad("the table of exports is outside the image", d.rva);
        if (uint64_t(t.ordinal_base) + t.functions > 65536 || !image_.inside(t.function_table, uint64_t(t.functions) * 4)
            || !image_.inside(t.name_table, uint64_t(t.names) * 4) || !image_.inside(t.ordinal_table, uint64_t(t.names) * 2))
            return bad("the table of exports is damaged", d.rva);
        const auto add = [&](uint32_t index, std::string name) {
            uint32_t rva = 0;
            if (!image_.read(t.function_table + uint64_t(index) * 4, rva)) return bad("the table of exports is damaged", d.rva);
            if (!rva) return true;                                                       // an ordinal that nothing has
            if (rva - d.rva < d.size) {
                std::string other;
                if (!text(rva, other)) return bad("an export goes to another library, and its name there is damaged", rva);
                image_.exports.push_back({kNone, name + "=" + other, false});
                return true;
            }
            if (!image_.inside(rva)) return bad("an export is outside the image", rva);
            image_.exports.push_back({rva, std::move(name), image_.executable(rva)});
            return true;
        };
        std::vector<bool> named(t.functions);
        for (uint32_t i = 0; i < t.names; ++i) {
            uint32_t rva = 0;
            uint16_t index = 0;
            std::string name;
            if (!image_.read(t.name_table + uint64_t(i) * 4, rva) || !image_.read(t.ordinal_table + uint64_t(i) * 2, index) || !text(rva, name))
                return bad("the name of an export is damaged", rva);
            if (index >= t.functions) return bad("the name of an export belongs to no function", rva);
            named[index] = true;
            if (!add(index, std::move(name))) return false;
        }
        for (uint32_t i = 0; i < t.functions; ++i)
            if (!named[i] && !add(i, "#" + std::to_string(t.ordinal_base + i))) return false;
        return true;
    }

    bool imports_of(uint64_t library, uint64_t names, uint64_t slots) {
        Import item;
        if (!text(library, item.library)) return bad("the name of an imported library is damaged", library);
        for (;; names += 8, slots += 8) {
            uint64_t entry = 0;
            if (!image_.read(names, entry)) return bad("the imports of a library run out of the image", names);
            if (!entry) return true;
            if (!image_.inside(slots, 8) || image_.imports.size() >= image_.memory.size() / 8)
                return bad("the imports of a library run out of the image", slots);
            item.slot = slots;
            if (entry >> 63) item.name = "#" + std::to_string(entry & 0xFFFF);
            else if (entry >> 31 || !text(entry + 2, item.name)) return bad("the name of an import is damaged", names);      // 2 bytes in front: a hint
            image_.imports.push_back(item);
        }
    }
    bool imports() {
        if (!directories_[kImports].rva) return true;
        for (uint64_t at = directories_[kImports].rva;; at += sizeof(ImportedLibrary)) {
            ImportedLibrary d;
            if (!image_.read(at, d)) return bad("the table of imports runs out of the image", at);
            if (!d.library || !d.slots) return true;                                     // where Windows stops too
            if (!imports_of(d.library, d.names ? d.names : d.slots, d.slots)) return false;
        }
    }
    bool delayed_imports() {
        if (!directories_[kDelayedImports].rva) return true;
        for (uint64_t at = directories_[kDelayedImports].rva;; at += sizeof(DelayedLibrary)) {
            DelayedLibrary d;
            if (!image_.read(at, d)) return bad("the table of delayed imports runs out of the image", at);
            if (!d.library) return true;
            if (!(d.attributes & 1)) return bad("a table of delayed imports with addresses of 32 bits, which an x86-64 image cannot have", at);
            if (!imports_of(d.library, d.names, d.slots)) return false;
        }
    }

    bool relocations() {
        const DirectoryEntry d = directories_[kRelocations];
        if (!d.rva) return true;
        const uint64_t end = uint64_t(d.rva) + d.size;
        if (!image_.inside(d.rva, d.size)) return bad("the relocations are outside the image", d.rva);
        for (uint64_t at = d.rva; at + 8 <= end;) {
            uint32_t page = 0, bytes = 0;
            if (!image_.read(at, page) || !image_.read(at + 4, bytes)) return bad("a block of relocations is damaged", at);
            if (!page && !bytes) break;                                                  // padding
            if (bytes < 8 || bytes & 1 || at + bytes > end) return bad("a block of relocations is damaged", at);
            for (uint64_t e = at + 8; e < at + bytes; e += 2) {
                uint16_t entry = 0;
                uint64_t value = 0;
                if (!image_.read(e, entry)) return bad("a block of relocations is damaged", at);
                const uint64_t slot = uint64_t(page) + (entry & 0xFFF);
                switch (entry >> 12) {
                case 0: break;                                                           // padding
                case 3:                                                                  // half an address, in images that stay below 4 GB: no pointer to go by
                    if (!image_.inside(slot, 4)) return bad("a relocation is outside the image", slot);
                    break;
                case 10:
                    if (!image_.read(slot, value)) return bad("a relocation is outside the image", slot);
                    if (image_.inside(value - image_.preferred_base)) image_.pointers.push_back({slot, value - image_.preferred_base});
                    break;
                default: return bad("a relocation of a kind that an x86-64 image does not have", slot);
                }
            }
            at += bytes;
        }
        auto& list = image_.pointers;
        std::sort(list.begin(), list.end(), [](const PointerSlot& a, const PointerSlot& b) { return a.slot < b.slot; });
        list.erase(std::unique(list.begin(), list.end(), [](const PointerSlot& a, const PointerSlot& b) { return a.slot == b.slot; }), list.end());
        return true;
    }

    bool thread_local_storage() {
        const DirectoryEntry d = directories_[kThreadLocal];
        if (!d.rva) return true;
        const uint64_t base = image_.preferred_base;
        ThreadLocal t;
        if (!image_.read(d.rva, t) || t.end < t.start || (t.end != t.start && !image_.inside(t.start - base, t.end - t.start))
            || !image_.inside(t.index - base, 4)) return bad("the directory of thread-local storage is damaged", d.rva);
        if (image_.inside(t.start - base)) image_.tls_template = t.start - base;
        if (t.callbacks) for (uint64_t at = t.callbacks - base;; at += 8) {
            uint64_t callback = 0;
            if (!image_.read(at, callback)) return bad("the list of thread-local storage callbacks runs out of the image", at);
            if (!callback) break;
            if (!image_.executable(callback - base)) return bad("a callback of thread-local storage is not code", at);
            image_.initializers.push_back(callback - base);
        }
        return true;
    }

    const std::vector<uint8_t>& file_;
    Image& image_;
    std::string& error_;
    DirectoryEntry directories_[kDirectories];
    uint32_t entry_ = 0;
};

}  // namespace

bool damaged(std::string& error, const char* what, uint64_t rva) {
    char where[40] = "";
    if (rva != kNone) std::snprintf(where, sizeof where, " (at 0x%" PRIx64 " of the image)", rva);
    error = std::string(what) + where;
    return false;
}

bool read_pe(const std::vector<uint8_t>& file, Image& out, std::string& error) { return Reader(file, out, error).run(); }

}  // namespace nue::x64recomp
