// Files as the console's linker writes them, for tests: a DOL and a REL, from the description of their formats and not with anything of the module.
#pragma once
#include "nue_legacy/dol/loader/executables.hpp"

#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::dol::test {

using Bytes = std::vector<uint8_t>;

inline void put16(Bytes& to, size_t at, uint32_t v) { to[at] = uint8_t(v >> 8); to[at + 1] = uint8_t(v); }
inline void put32(Bytes& to, size_t at, uint32_t v) { put16(to, at, v >> 16); put16(to, at + 2, v & 0xFFFF); }
inline uint32_t get16(const Bytes& from, size_t at) { return uint32_t(from[at]) << 8 | from[at + 1]; }
inline uint32_t get32(const Bytes& from, size_t at) { return get16(from, at) << 16 | get16(from, at + 2); }
inline void add32(Bytes& to, uint32_t v) { to.resize(to.size() + 4); put32(to, to.size() - 4, v); }
inline Bytes words(std::initializer_list<uint32_t> values) {
    Bytes b;
    for (const uint32_t v : values) add32(b, v);
    return b;
}
inline void align(Bytes& b, size_t to) { b.resize((b.size() + to - 1) / to * to); }

// The few instructions that tests without the recompiler need.
inline uint32_t bl(uint32_t from, uint32_t to) { return 0x48000001 | ((to - from) & 0x03FFFFFC); }
inline uint32_t lis(uint32_t r, uint32_t upper) { return 15u << 26 | r << 21 | (upper & 0xFFFF); }
inline uint32_t li(uint32_t r, uint32_t v) { return 14u << 26 | r << 21 | (v & 0xFFFF); }
inline uint32_t addi(uint32_t to, uint32_t from, uint32_t v) { return 14u << 26 | to << 21 | from << 16 | (v & 0xFFFF); }
inline uint32_t ori(uint32_t to, uint32_t from, uint32_t v) { return 24u << 26 | from << 21 | to << 16 | (v & 0xFFFF); }
inline constexpr uint32_t kBlr = 0x4E800020, kNopWord = 0x60000000;

struct DolFile {
    struct Part { uint32_t address; Bytes bytes; };
    std::vector<Part> text, data;
    uint32_t bss_address = 0, bss_size = 0, entry = 0;

    Bytes write() const {
        Bytes f(0x100);
        const auto section = [&](size_t n, const Part& p) {
            align(f, 32);
            const uint32_t offset = uint32_t(f.size());
            f.insert(f.end(), p.bytes.begin(), p.bytes.end());
            put32(f, n * 4, offset);
            put32(f, 0x48 + n * 4, p.address);
            put32(f, 0x90 + n * 4, uint32_t(p.bytes.size()));
        };
        for (size_t n = 0; n < text.size(); ++n) section(n, text[n]);
        for (size_t n = 0; n < data.size(); ++n) section(7 + n, data[n]);
        align(f, 32);
        put32(f, 0xD8, bss_address);
        put32(f, 0xDC, bss_size);
        put32(f, 0xE0, entry);
        return f;
    }
};

struct RelFile {
    struct Part { Bytes bytes; bool execute = false; uint32_t bss = 0; };
    struct Entry { uint32_t distance, type, section, addend; };
    uint32_t id = 1, version = 3, prolog_section = 0, prolog = 0, epilog_section = 0, epilog = 0, unresolved_section = 0, unresolved = 0;
    std::vector<Part> sections = std::vector<Part>(1);              // 0 is never used
    std::vector<std::pair<uint32_t, std::vector<Entry>>> lists;     // one for each module, in the order in which they are written

    uint32_t add(Bytes bytes, bool execute) { sections.push_back({std::move(bytes), execute, 0}); return uint32_t(sections.size()) - 1; }
    uint32_t add_bss(uint32_t size) { sections.push_back({{}, false, size}); return uint32_t(sections.size()) - 1; }
    // One relocation, as the linker writes it: in the order of the places, with a word that says the section, and one that does nothing where a distance is too large.
    void relocate(uint32_t module, uint32_t section, uint32_t place, uint32_t type, uint32_t target_section, uint32_t addend) {
        std::vector<Entry>& l = list(module);
        auto& at = at_[module];
        if (l.empty() || at.first != section) {
            l.push_back({0, kSection, section, 0});
            at = {section, 0};
        }
        while (place - at.second > 0xFFFF) {
            l.push_back({0xFFFF, kNop, 0, 0});
            at.second += 0xFFFF;
        }
        l.push_back({place - at.second, type, target_section, addend});
        at.second = place;
    }
    std::vector<Entry>& list(uint32_t module) {
        for (auto& l : lists) if (l.first == module) return l.second;
        return lists.emplace_back(module, std::vector<Entry>()).second;
    }

    Bytes write() const {
        const uint32_t header = version == 1 ? 0x40 : version == 2 ? 0x48 : 0x4C;
        Bytes f(header + sections.size() * 8);
        uint32_t bss = 0;
        put32(f, 0x00, id);
        put32(f, 0x0C, uint32_t(sections.size()));
        put32(f, 0x10, header);
        for (size_t n = 0; n < sections.size(); ++n) {
            const Part& s = sections[n];
            const size_t at = header + n * 8;
            put32(f, at + 4, uint32_t(s.bytes.size()) + s.bss);
            bss += s.bss;
            if (s.bytes.empty()) continue;
            align(f, 32);
            put32(f, at, uint32_t(f.size()) | uint32_t(s.execute));
            f.insert(f.end(), s.bytes.begin(), s.bytes.end());
        }
        align(f, 4);
        const uint32_t imports = uint32_t(f.size());
        f.resize(f.size() + lists.size() * 8);
        for (size_t n = 0; n < lists.size(); ++n) {
            put32(f, imports + n * 8, lists[n].first);
            put32(f, imports + n * 8 + 4, uint32_t(f.size()));
            for (const Entry& e : lists[n].second) entry(f, e);
            entry(f, {0, kEnd, 0, 0});
        }
        put32(f, 0x1C, version);
        put32(f, 0x20, bss);
        put32(f, 0x28, imports);
        put32(f, 0x2C, uint32_t(lists.size()) * 8);
        f[0x30] = uint8_t(prolog_section);
        f[0x31] = uint8_t(epilog_section);
        f[0x32] = uint8_t(unresolved_section);
        put32(f, 0x34, prolog);
        put32(f, 0x38, epilog);
        put32(f, 0x3C, unresolved);
        if (version >= 2) {
            put32(f, 0x40, 32);
            put32(f, 0x44, 8);
        }
        if (version >= 3) put32(f, 0x48, imports);
        return f;
    }

private:
    static void entry(Bytes& f, const Entry& e) {
        f.resize(f.size() + 8);
        const size_t at = f.size() - 8;
        put16(f, at, e.distance);
        f[at + 2] = uint8_t(e.type);
        f[at + 3] = uint8_t(e.section);
        put32(f, at + 4, e.addend);
    }
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> at_;          // of each list: the section and the place it is at
};

}  // namespace nue::legacy::dol::test
