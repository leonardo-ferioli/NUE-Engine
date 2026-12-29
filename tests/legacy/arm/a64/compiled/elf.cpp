#include "a64/compiled/elf.hpp"

#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace a64_compiled {
namespace {

using nue::legacy::arm::Import;
using nue::legacy::arm::Segment;

class File {
public:
    explicit File(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    uint64_t number(uint64_t at, uint32_t size) const {
        uint64_t v = 0;
        if (at <= bytes.size() && size <= bytes.size() - at) std::memcpy(&v, bytes.data() + at, size);
        return v;
    }
    std::string text(uint64_t at) const {
        std::string s;
        for (; at < bytes.size() && bytes[at]; ++at) s += char(bytes[at]);
        return s;
    }
    std::vector<uint8_t> bytes;
};
struct Section { std::string name; uint32_t type, link; uint64_t flags, address, offset, size; };

}  // namespace

const Symbol* Library::find(const std::string& name) const {
    for (const Symbol& s : symbols) if (s.defined && s.name == name) return &s;
    return nullptr;
}

bool read_library(const std::string& path, Library& to, std::string* error) {
    const File f(path);
    const auto give = [&](const std::string& what) { *error = path + ": " + what; return false; };
    if (f.bytes.size() < 64 || std::memcmp(f.bytes.data(), "\x7F" "ELF\x02\x01", 6) != 0) return give("no little-endian ELF file of 64 bits");
    if (f.number(16, 2) != 3 || f.number(18, 2) != 183) return give("no shared library for 64-bit ARM");
    nue::legacy::arm::Program& p = to.program;
    p.isa = nue::legacy::arm::Isa::A64;
    p.relocatable = true;
    p.id = {1, 2, 3, 4};

    for (uint64_t k = 0, at = f.number(32, 8); k < f.number(56, 2); ++k, at += f.number(54, 2)) {                // the program headers
        const uint64_t type = f.number(at, 4), flags = f.number(at + 4, 4), offset = f.number(at + 8, 8), address = f.number(at + 16, 8), bytes = f.number(at + 32, 8), size = f.number(at + 40, 8);
        if (type == 7) to.threads = {address, bytes, size, f.number(at + 48, 8)};                                // PT_TLS
        if (type != 1 || !size) continue;                                                                       // PT_LOAD
        if (offset > f.bytes.size() || bytes > f.bytes.size() - offset) return give("cut short");
        Segment s;
        s.execute = flags & 1;
        s.write = flags & 2;
        s.name = (s.execute ? "text" : s.write ? "data" : "rodata") + std::to_string(p.segments.size());
        s.address = address;
        s.size = size;
        s.bytes.assign(f.bytes.begin() + std::ptrdiff_t(offset), f.bytes.begin() + std::ptrdiff_t(offset + bytes));
        p.segments.push_back(std::move(s));
    }
    if (p.segments.empty()) return give("nothing in it");

    std::vector<Section> sections;
    const uint64_t first = f.number(40, 8), each = f.number(58, 2), names = f.number(first + f.number(62, 2) * each + 24, 8);
    for (uint64_t n = 0; n < f.number(60, 2); ++n) {
        const uint64_t s = first + n * each;
        sections.push_back({f.text(names + f.number(s, 4)), uint32_t(f.number(s + 4, 4)), uint32_t(f.number(s + 40, 4)), f.number(s + 8, 8), f.number(s + 16, 8), f.number(s + 24, 8), f.number(s + 32, 8)});
    }
    for (const Section& s : sections) {
        if (s.name == ".eh_frame_hdr") p.eh_frame_header = s.address;
        if (s.name == ".eh_frame") to.eh_frame = s.address, to.eh_frame_size = s.size;
        if (s.type == 14) for (uint64_t at = 0; at < s.size; at += 8) to.constructors.push_back(s.address + at);                  // SHT_INIT_ARRAY
        if (s.type != 11 || s.link >= sections.size()) continue;                                                                  // SHT_DYNSYM
        for (uint64_t at = s.offset; at < s.offset + s.size; at += 24) {
            const uint32_t kind = uint32_t(f.number(at + 4, 1)) & 15;
            Symbol y;
            y.name = f.text(sections[s.link].offset + f.number(at, 4));
            y.value = f.number(at + 8, 8);
            y.size = f.number(at + 16, 8);
            y.defined = f.number(at + 6, 2) != 0;
            y.function = kind == 2;
            y.thread_local_ = kind == 6;
            if (y.defined && y.function) p.functions.push_back({y.value, y.size, y.name, false});
            to.symbols.push_back(std::move(y));
        }
    }
    for (const Section& s : sections) {
        if (s.type != 4 || !(s.flags & 2)) continue;                                                                              // SHT_RELA, and part of what is loaded
        for (uint64_t at = s.offset; at < s.offset + s.size; at += 24) {
            const Relocation r = {f.number(at, 8), uint32_t(f.number(at + 8, 4)), uint32_t(f.number(at + 12, 4)), int64_t(f.number(at + 16, 8))};
            if (r.symbol && r.symbol >= to.symbols.size()) return give("a relocation without a symbol");
            to.relocations.push_back(r);
            switch (r.type) {
                case RELATIVE: p.pointers.push_back({r.at, uint64_t(r.addend)}); break;
                case ABS64: case GLOB_DAT: case JUMP_SLOT: {
                    const Symbol& y = to.symbols[r.symbol];
                    if (y.defined) p.pointers.push_back({r.at, y.value + uint64_t(r.addend)});                                    // nobody else defines it here
                    else p.imports.push_back(Import{r.at, "", y.name, false, false});
                    break;
                }
                case TLS_TPREL64: case TLSDESC: break;                                                                            // the loader's business, see process.cpp
                default: return give("relocation " + std::to_string(r.type));
            }
        }
    }
    return true;
}

}  // namespace a64_compiled
