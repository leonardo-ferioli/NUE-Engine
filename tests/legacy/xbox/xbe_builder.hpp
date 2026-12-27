// Writes an XBE for the tests: headers, certificate, sections, import table. No file of the console or of its SDK is needed.
//
//   XbeBuilder x;
//   x.section(".text", 0x11000, code, kCode);  x.section(".rdata", 0x12000, data, kPreload);
//   x.entry = 0x11000;  x.imports = 0x12000;                       // the table is part of the data: words 0x80000000 | ordinal, then 0
//   std::vector<uint8_t> file = x.build();
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace xbox_test {

enum : uint32_t { kWritable = 1, kPreload = 2, kExecutable = 4, kCode = kPreload | kExecutable, kData = kPreload | kWritable };

struct XbeBuilder {
    struct Section { std::string name; uint32_t address, size, flags; std::vector<uint8_t> bytes; };
    std::vector<Section> sections;
    uint32_t entry = 0, imports = 0, entry_key = 0xA8FC57AB, imports_key = 0x5B6D40B6;     // retail
    uint32_t title_id = 0x4E550001, region = 7, stack = 0x10000, tls = 0;
    std::u16string title = u"NUE";
    // What most tests have no use for. `tls` is the address of a directory that the test puts into a section of its own.
    struct Library { std::string name; uint16_t major, minor, build, flags; };
    std::vector<Library> libraries, features;                               // features need a header of 0x180 bytes or more
    std::string debug_path;                                                 // the name of the file is its last part
    std::u16string debug_file_unicode;
    uint32_t header_size = 0x178;                                           // newer SDKs: 0x180, 0x184

    void section(const std::string& name, uint32_t address, std::vector<uint8_t> bytes, uint32_t flags, uint32_t size = 0) {
        sections.push_back({name, address, size ? size : uint32_t(bytes.size()), flags, std::move(bytes)});
    }
    static constexpr uint32_t kBase = 0x10000;
    uint32_t certificate_offset() const { return header_size; }
    uint32_t headers_offset() const { return header_size + 0x1D0; }         // 0x348 with the smallest header
    uint32_t header_of(size_t n) const { return kBase + headers_offset() + uint32_t(n) * 56; }      // guest address of a section's header

    std::vector<uint8_t> build() const {
        std::vector<uint8_t> f(0x1000);
        const uint32_t kCertificate = certificate_offset(), kHeaders = headers_offset();
        const auto put = [&](size_t at, uint32_t v) { std::memcpy(&f[at], &v, 4); };
        std::memcpy(f.data(), "XBEH", 4);
        uint32_t end = kBase + 0x1000;
        for (const Section& s : sections) end = std::max(end, s.address + s.size);
        put(0x104, kBase); put(0x108, 0x1000); put(0x10C, ((end + 0xFFF) & ~0xFFFu) - kBase); put(0x110, header_size);
        put(0x118, kBase + kCertificate); put(0x11C, uint32_t(sections.size())); put(0x120, kBase + kHeaders);
        put(0x128, entry ^ entry_key); put(0x12C, tls); put(0x130, stack); put(0x134, 0x100000); put(0x138, 0x1000); put(0x158, imports ^ imports_key);
        put(kCertificate, 0x1D0); put(kCertificate + 8, title_id); put(kCertificate + 0xA0, region);
        for (size_t n = 0; n < title.size() && n < 40; ++n) std::memcpy(&f[kCertificate + 12 + 2 * n], &title[n], 2);
        size_t names = kHeaders + sections.size() * 56;
        const size_t counts = 0x1000 - 2 * (sections.size() + 1);                           // one counter for each boundary between neighbours
        for (size_t n = 0; n < sections.size(); ++n) {
            const Section& s = sections[n];
            const size_t h = kHeaders + n * 56;
            f.resize((f.size() + 0xFFF) & ~size_t(0xFFF));
            put(h, s.flags); put(h + 4, s.address); put(h + 8, s.size); put(h + 12, uint32_t(f.size())); put(h + 16, uint32_t(s.bytes.size())); put(h + 20, kBase + uint32_t(names));
            put(h + 28, kBase + uint32_t(counts + 2 * n)); put(h + 32, kBase + uint32_t(counts + 2 * n + 2));
            std::memcpy(&f[names], s.name.c_str(), s.name.size() + 1);
            names += s.name.size() + 1;
            f.insert(f.end(), s.bytes.begin(), s.bytes.end());
        }
        put_extras(f, (names + 3) & ~size_t(3));
        return f;
    }

private:
    // Behind the names of the sections, which leave enough room in a header of one page.
    void put_extras(std::vector<uint8_t>& f, size_t at) const {
        const auto put = [&](size_t where, uint32_t v) { std::memcpy(&f[where], &v, 4); };
        const auto list = [&](const std::vector<Library>& all, size_t count, size_t address) {
            if (all.empty()) return;
            put(count, uint32_t(all.size()));
            put(address, kBase + uint32_t(at));
            for (const Library& l : all) {
                std::memcpy(&f[at], l.name.data(), std::min<size_t>(8, l.name.size()));
                const uint16_t numbers[4] = {l.major, l.minor, l.build, l.flags};
                std::memcpy(&f[at + 8], numbers, 8);
                at += 16;
            }
        };
        list(libraries, 0x160, 0x164);
        list(features, 0x17C, 0x178);
        if (!debug_path.empty()) {
            const size_t last = debug_path.find_last_of('\\');
            put(0x14C, kBase + uint32_t(at));
            put(0x150, kBase + uint32_t(at + (last == std::string::npos ? 0 : last + 1)));
            std::memcpy(&f[at], debug_path.c_str(), debug_path.size() + 1);
            at = (at + debug_path.size() + 4) & ~size_t(3);
        }
        if (!debug_file_unicode.empty()) {
            put(0x154, kBase + uint32_t(at));
            std::memcpy(&f[at], debug_file_unicode.c_str(), 2 * (debug_file_unicode.size() + 1));
        }
    }
};

}  // namespace xbox_test
