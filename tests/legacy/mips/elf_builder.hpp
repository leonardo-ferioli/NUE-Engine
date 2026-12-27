// An ELF32 file for MIPS, made by a test in either byte order: sections, symbols, relocations and segments, with the section headers at the end of the file (as linkers write them) or right after the
// first header.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

class ElfBuilder {
public:
    explicit ElfBuilder(bool big_endian) : big_(big_endian) { sections_.push_back({}); symbols_.push_back({}); }

    uint16_t type = 2, machine = 8;
    uint32_t entry = 0;
    bool headers_first = false;            // the section headers before what they describe
    bool section_table = true;
    bool counts_in_first = false;          // as a file with more than 0xFF00 sections has them: the numbers that do not fit are in the first section header

    // Numbers of sections and symbols are those of the file: 0 is the empty one.
    uint32_t section(const std::string& name, uint32_t kind, uint32_t flags, uint32_t address, std::vector<uint8_t> bytes, uint32_t size = 0) {
        Section s;
        s.name = name; s.type = kind; s.flags = flags; s.address = address; s.size = size ? size : uint32_t(bytes.size()); s.bytes = std::move(bytes);
        sections_.push_back(std::move(s));
        return uint32_t(sections_.size()) - 1;
    }
    // A table that belongs to another section and uses the symbols: relocations with addends, or a console's own.
    uint32_t table(const std::string& name, uint32_t kind, uint32_t of_section, uint32_t entry_size, std::vector<uint8_t> bytes) {
        const uint32_t number = section(name, kind, 0, 0, std::move(bytes));
        sections_[number].link = kSymbolTable;
        sections_[number].info = of_section;
        sections_[number].entry_size = entry_size;
        return number;
    }
    uint32_t symbol(const std::string& name, uint32_t value, uint32_t size, uint8_t info, uint16_t section_number) {
        symbols_.push_back({name, value, size, info, section_number});
        return uint32_t(symbols_.size()) - 1;
    }
    void relocation(uint32_t section_number, uint32_t address, uint8_t kind, uint32_t symbol_number) { relocations_.push_back({section_number, address, symbol_number << 8 | kind}); }
    // A segment with the bytes of a section, and room for `memory` bytes.
    void segment(uint32_t kind, uint32_t flags, uint32_t section_number, uint32_t memory) { segments_.push_back({kind, flags, section_number, memory}); }

    std::vector<uint8_t> words(const std::vector<uint32_t>& list) const {
        std::vector<uint8_t> out;
        for (uint32_t w : list) put(out, w, 4);
        return out;
    }

    uint32_t header_of(uint32_t section_number) const { return headers_at_ + section_number * 40; }       // where it is in the file, after finish()

    std::vector<uint8_t> finish() {
        std::vector<Section> all = sections_;
        const uint32_t symtab = uint32_t(all.size());
        for (Section& s : all) if (s.link == kSymbolTable) s.link = symtab;
        if (symbols_.size() > 1) {
            Section names, table;
            names.name = ".strtab"; names.type = 3; names.bytes.push_back(0);
            table.name = ".symtab"; table.type = 2; table.entry_size = 16; table.link = symtab + 1;
            for (const Symbol& y : symbols_) {
                put(table.bytes, add_name(names.bytes, y.name), 4); put(table.bytes, y.value, 4); put(table.bytes, y.size, 4);
                put(table.bytes, y.info, 1); put(table.bytes, 0, 1); put(table.bytes, y.section, 2);
            }
            table.size = uint32_t(table.bytes.size());
            names.size = uint32_t(names.bytes.size());
            all.push_back(table);
            all.push_back(names);
        }
        for (uint32_t n = 1; n < sections_.size(); ++n) {
            Section r;
            r.name = ".rel" + sections_[n].name; r.type = 9; r.entry_size = 8; r.link = symtab; r.info = n;
            for (const Relocation& e : relocations_) if (e.section == n) { put(r.bytes, e.address, 4); put(r.bytes, e.info, 4); }
            r.size = uint32_t(r.bytes.size());
            if (r.size) all.push_back(r);
        }
        Section titles;
        titles.name = ".shstrtab"; titles.type = 3; titles.bytes.push_back(0);
        all.push_back(titles);
        std::vector<uint32_t> title;
        for (Section& s : all) title.push_back(add_name(all.back().bytes, s.name));
        all.back().size = uint32_t(all.back().bytes.size());
        if (counts_in_first) { all[0].size = uint32_t(all.size()); all[0].link = uint32_t(all.size()) - 1; }

        uint32_t at = 52 + uint32_t(segments_.size()) * 32;
        const uint32_t header_bytes = uint32_t(all.size()) * 40;
        if (headers_first && section_table) { headers_at_ = at; at += header_bytes; }
        for (Section& s : all) {
            if (s.type == 0) continue;
            at = (at + 3) & ~3u;
            s.offset = at;
            if (s.type != 8) at += uint32_t(s.bytes.size());
        }
        if (!headers_first) { at = (at + 3) & ~3u; headers_at_ = at; }

        std::vector<uint8_t> file;
        for (uint8_t b : {uint8_t(0x7F), uint8_t('E'), uint8_t('L'), uint8_t('F'), uint8_t(1), uint8_t(big_ ? 2 : 1), uint8_t(1)}) file.push_back(b);
        file.resize(16);
        put(file, type, 2); put(file, machine, 2); put(file, 1, 4); put(file, entry, 4);
        put(file, segments_.empty() ? 0 : 52, 4); put(file, section_table ? headers_at_ : 0, 4); put(file, 0, 4);
        put(file, 52, 2); put(file, 32, 2); put(file, uint32_t(segments_.size()), 2);
        put(file, 40, 2);
        put(file, section_table && !counts_in_first ? uint32_t(all.size()) : 0, 2);
        put(file, !section_table ? 0 : counts_in_first ? 0xFFFF : uint32_t(all.size()) - 1, 2);
        for (const Segment& g : segments_) {
            const Section& s = all[g.section];
            for (uint32_t v : {g.type, s.offset, s.address, s.address, uint32_t(s.bytes.size()), g.memory, g.flags, 4u}) put(file, v, 4);
        }
        const auto headers = [&] {
            for (size_t n = 0; n < all.size(); ++n) {
                const Section& s = all[n];
                for (uint32_t v : {title[n], s.type, s.flags, s.address, s.offset, s.size, s.link, s.info, 4u, s.entry_size}) put(file, v, 4);
            }
        };
        if (headers_first && section_table) headers();
        for (const Section& s : all) {
            if (s.type == 0 || s.type == 8) continue;
            file.resize(s.offset);
            file.insert(file.end(), s.bytes.begin(), s.bytes.end());
        }
        if (!headers_first && section_table) { file.resize(headers_at_); headers(); }
        return file;
    }

private:
    static constexpr uint32_t kSymbolTable = 0xFFFFFFFF;
    struct Section { std::string name; uint32_t type = 0, flags = 0, address = 0, size = 0, link = 0, info = 0, entry_size = 0, offset = 0; std::vector<uint8_t> bytes; };
    struct Symbol { std::string name; uint32_t value = 0, size = 0; uint8_t info = 0; uint16_t section = 0; };
    struct Relocation { uint32_t section = 0, address = 0, info = 0; };
    struct Segment { uint32_t type = 0, flags = 0, section = 0, memory = 0; };

    void put(std::vector<uint8_t>& out, uint32_t v, unsigned bytes) const { for (unsigned i = 0; i < bytes; ++i) out.push_back(uint8_t(v >> 8 * (big_ ? bytes - 1 - i : i))); }
    static uint32_t add_name(std::vector<uint8_t>& table, const std::string& name) {
        if (name.empty()) return 0;
        const uint32_t at = uint32_t(table.size());
        table.insert(table.end(), name.begin(), name.end());
        table.push_back(0);
        return at;
    }

    bool big_;
    uint32_t headers_at_ = 0;
    std::vector<Section> sections_;
    std::vector<Symbol> symbols_;
    std::vector<Relocation> relocations_;
    std::vector<Segment> segments_;
};

}  // namespace nue::legacy::mips::test
