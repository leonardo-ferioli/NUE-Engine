// The executable's header, sections, certificate and import table. Offsets: xboxdevwiki, checked against pyxbe (MIT) and a homebrew program.
#include "nue_legacy/xbox/loader/kernel_exports.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_legacy/xbox/memory_map.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::loader {
namespace {
constexpr struct { uint32_t entry, imports; } kKeys[] = {{0xA8FC57AB, 0x5B6D40B6}, {0x94859D4B, 0xEFB1F152}, {0xE682F45B, 0x46437DCD}, {0x40B5C16E, 0x2290059D}};

struct Reader {
    std::span<const uint8_t> file;
    bool ok = true;
    bool has(uint64_t offset, uint64_t bytes) const { return offset <= file.size() && bytes <= file.size() - offset; }
    uint32_t u32(uint64_t offset) { uint32_t v = 0; if (has(offset, 4)) std::memcpy(&v, file.data() + offset, 4); else ok = false; return v; }
    uint16_t u16(uint64_t offset) { uint16_t v = 0; if (has(offset, 2)) std::memcpy(&v, file.data() + offset, 2); else ok = false; return v; }
    std::string text(uint64_t offset, size_t longest) {
        std::string s;
        for (; s.size() < longest && has(offset + s.size(), 1) && file[offset + s.size()]; ) s += char(file[offset + s.size()]);
        return s;
    }
};
bool fail(std::string* error, std::string text) { if (error) *error = "XBE: " + std::move(text); return false; }

std::string utf8(Reader& r, uint64_t offset, unsigned units) {
    std::string s;
    for (unsigned n = 0; n < units; ++n) {
        uint32_t c = r.u16(offset + 2 * n);
        if (c == 0) break;
        if (c >= 0xD800 && c < 0xDC00 && n + 1 < units) {
            const uint32_t low = r.u16(offset + 2 * n + 2);
            if (low >= 0xDC00 && low < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00); ++n; }
        }
        if (c < 0x80) s += char(c);
        else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
        else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    }
    return s;
}
}  // namespace

bool parse(std::span<const uint8_t> file, Xbe& x, std::string* error) {
    x = {};
    Reader r{file};
    if (!r.has(0, 0x178) || std::memcmp(file.data(), "XBEH", 4) != 0) return fail(error, "not an executable of the Xbox");
    x.base = r.u32(0x104);
    x.headers_size = r.u32(0x108);
    x.image_size = r.u32(0x10C);
    if (x.base != kImageBase) return fail(error, "its base address is not 0x00010000");
    if (!r.has(0, x.headers_size) || x.headers_size > x.image_size || uint64_t(x.base) + x.image_size > kUserEnd) return fail(error, "its sizes are damaged");
    // Addresses in the headers are guest addresses inside the headers.
    const auto offset = [&](uint32_t address, uint32_t bytes) -> uint64_t {
        if (address < x.base || address - x.base > x.headers_size || bytes > x.headers_size - (address - x.base)) { r.ok = false; return 0; }
        return address - x.base;
    };

    const uint32_t entry = r.u32(0x128), imports = r.u32(0x158);
    if (entry >> 28 == 4) x.keys = XbeKeys::Chihiro;
    else if (imports & 0x80000000) x.keys = XbeKeys::Debug;
    const auto fits = [&](XbeKeys k) { return (entry ^ kKeys[size_t(k)].entry) - x.base < x.image_size && (imports ^ kKeys[size_t(k)].imports) - x.base < x.image_size; };
    if (!fits(x.keys)) {
        x.keys = XbeKeys::Retail;
        for (const XbeKeys k : {XbeKeys::Retail, XbeKeys::Debug, XbeKeys::Beta, XbeKeys::Chihiro}) if (fits(k)) { x.keys = k; break; }
        if (!fits(x.keys)) return fail(error, "its entry point is hidden with constants that are not known");
    }
    x.entry = entry ^ kKeys[size_t(x.keys)].entry;
    x.imports_address = imports ^ kKeys[size_t(x.keys)].imports;
    x.init_flags = r.u32(0x124);
    x.tls_directory = r.u32(0x12C);
    x.stack_size = r.u32(0x130);
    x.heap_reserve = r.u32(0x134);
    x.heap_commit = r.u32(0x138);

    x.certificate_address = r.u32(0x118);
    const uint64_t c = offset(x.certificate_address, 0x1D0);
    if (r.ok) {
        x.certificate.title_id = r.u32(c + 8);
        x.certificate.title_name = utf8(r, c + 12, 40);
        x.certificate.allowed_media = r.u32(c + 0x9C);
        x.certificate.region = r.u32(c + 0xA0);
        x.certificate.ratings = r.u32(c + 0xA4);
        x.certificate.disc = r.u32(c + 0xA8);
        x.certificate.version = r.u32(c + 0xAC);
    }

    const uint32_t count = r.u32(0x11C), headers = r.u32(0x120);
    if (count > 4096) return fail(error, "it has too many sections");
    const uint64_t first = offset(headers, count * 56);
    for (uint32_t n = 0; r.ok && n < count; ++n) {
        const uint64_t at = first + n * 56;
        XbeSection s;
        s.header = headers + n * 56;
        s.flags = r.u32(at);
        s.address = r.u32(at + 4);
        s.size = r.u32(at + 8);
        s.file_offset = r.u32(at + 12);
        s.file_size = r.u32(at + 16);
        const uint32_t name = r.u32(at + 20);
        if (name) s.name = r.text(offset(name, 1), 64);
        s.head_count = r.u32(at + 28);
        s.tail_count = r.u32(at + 32);
        if (s.head_count) offset(s.head_count, 2);
        if (s.tail_count) offset(s.tail_count, 2);
        s.file_size = std::min(s.file_size, s.size);
        if (s.address < x.base || uint64_t(s.address) + s.size > uint64_t(x.base) + x.image_size || !r.has(s.file_offset, s.file_size)) return fail(error, "section " + s.name + " is outside the file or the image");
        x.sections.push_back(std::move(s));
    }
    const uint32_t libraries = r.u32(0x160);
    if (libraries && libraries < 256) {
        const uint64_t at = offset(r.u32(0x164), libraries * 16);
        for (uint32_t n = 0; r.ok && n < libraries; ++n) x.libraries.push_back({r.text(at + n * 16, 8), r.u16(at + n * 16 + 8), r.u16(at + n * 16 + 10), r.u16(at + n * 16 + 12), r.u16(at + n * 16 + 14)});
    }
    if (!r.ok) return fail(error, "its headers point outside themselves");

    const auto in_file = [&](uint32_t address) -> uint64_t {
        for (const XbeSection& s : x.sections) if (address - s.address < s.file_size && s.file_size - (address - s.address) >= 4) return uint64_t(s.file_offset) + (address - s.address);
        return ~0ull;
    };
    for (uint32_t address = x.imports_address;; address += 4) {
        const uint64_t at = in_file(address);
        if (at == ~0ull) return fail(error, "its import table has no end");
        const uint32_t v = r.u32(at);
        if (v == 0) break;
        if (!(v & 0x80000000) || (v & 0x7FFFFFFF) > 0xFFFF) return fail(error, "its import table is damaged");
        x.imports.push_back(v & 0x7FFFFFFF);
    }
    return true;
}

x86::Program to_program(std::span<const uint8_t> file, const Xbe& x, const std::string& name) {
    x86::Program p;
    p.name = name;
    p.entry = x.entry;
    p.sections.push_back({"headers", x.base, x.headers_size, false, false, {file.begin(), file.begin() + ptrdiff_t(x.headers_size)}});
    for (const XbeSection& s : x.sections) {
        const auto from = file.begin() + ptrdiff_t(s.file_offset);
        p.sections.push_back({s.name, s.address, s.size, (s.flags & kSectionExecutable) != 0, (s.flags & kSectionWritable) != 0, {from, from + ptrdiff_t(s.file_size)}});
    }
    for (size_t n = 0; n < x.imports.size(); ++n) {
        const uint32_t ordinal = x.imports[n];
        const KernelExport* e = find_export(ordinal);
        p.imports.push_back({x.imports_address + uint32_t(4 * n), "xboxkrnl:" + std::to_string(ordinal) + (e ? " " + std::string(e->name) : std::string()), e && e->kind == ExportKind::Data, returns(ordinal)});
    }
    return p;
}

}  // namespace nue::legacy::xbox::loader
