// The symbols of a program file, for whoever has one that was not stripped: names of functions, and of labels in assembly code.
#include "recomp/unit.hpp"

#include <algorithm>

namespace nue::legacy::cell_spu::tool {
namespace {
constexpr uint32_t kHeader = 52, kSectionHeader = 40, kSymbol = 16, kSymbolTable = 2, kExecutable = 4;
enum Type : uint32_t { kNoType = 0, kFunction = 2 };

class Reader {
public:
    explicit Reader(std::span<const uint8_t> f) : f_(f) {}
    bool holds(uint64_t at, uint64_t size) const { return at <= f_.size() && size <= f_.size() - at; }
    uint32_t half(size_t at) const { return uint32_t(f_[at]) << 8 | f_[at + 1]; }
    uint32_t word(size_t at) const { return half(at) << 16 | half(at + 2); }
    uint8_t byte(size_t at) const { return f_[at]; }
    std::string text(size_t at, size_t end) const {
        std::string s;
        for (; at < end && f_[at]; ++at) s += char(f_[at]);
        return s;
    }
private:
    std::span<const uint8_t> f_;
};
struct Section { uint32_t type, flags, offset, size, link, entry; };
}  // namespace

void read_symbols(std::span<const uint8_t> elf, std::vector<Symbol>& symbols) {
    const Reader f(elf);
    if (!f.holds(0, kHeader)) return;
    const uint32_t table = f.word(32), count = f.half(48);
    if (!table || !count || f.half(46) != kSectionHeader || !f.holds(table, uint64_t(count) * kSectionHeader)) return;
    std::vector<Section> sections;
    for (uint32_t n = 0; n < count; ++n) {
        const size_t at = table + size_t(n) * kSectionHeader;
        sections.push_back({f.word(at + 4), f.word(at + 8), f.word(at + 16), f.word(at + 20), f.word(at + 24), f.word(at + 36)});
    }
    for (const Section& s : sections) {
        if (s.type != kSymbolTable || s.entry != kSymbol || s.link >= count || !f.holds(s.offset, s.size) || !f.holds(sections[s.link].offset, sections[s.link].size)) continue;
        const Section& names = sections[s.link];
        for (uint32_t at = s.offset; at + kSymbol <= s.offset + s.size; at += kSymbol) {
            const uint32_t name = f.word(at), address = f.word(at + 4), type = f.byte(at + 12) & 15u, where = f.half(at + 14);
            const bool label = type == kNoType && name && f.byte(at + 12) >> 4;                    // one without a type counts when other files can see it
            if ((type != kFunction && !label) || !where || where >= count || !(sections[where].flags & kExecutable)) continue;
            if (address >= kLocalStore || address % 4) continue;
            symbols.push_back({name < names.size ? f.text(names.offset + name, names.offset + names.size) : std::string(), address, type == kFunction});
        }
    }
    std::stable_sort(symbols.begin(), symbols.end(), [](const Symbol& a, const Symbol& b) { return a.address < b.address; });
}

}  // namespace nue::legacy::cell_spu::tool
