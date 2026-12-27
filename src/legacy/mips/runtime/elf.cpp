// ELF32 for MIPS: the header, the two tables of headers, the symbols, and a plain executable as a Program. The file comes from outside, so every offset and count is checked against its length before it is
// used: a table that does not fit ends the reading with a message, and what a caller asks for by offset (u16, u32, bytes) is answered with nothing when it lies outside.
#include "nue_legacy/mips/elf.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace nue::legacy::mips {

namespace {
constexpr uint32_t kHeaderSize = 52, kSegmentSize = 32, kSectionSize = 40, kSymbolSize = 16;
// e_type, p_type, sh_type, sh_flags, symbol types and special section numbers of the System V ABI and its MIPS supplement
constexpr uint16_t kMachineMips = 8, kObjectFile = 1, kLastSection = 0xFF00, kSectionElsewhere = 0xFFFF;
constexpr uint32_t kLoad = 1, kSegmentRegisters = 0x70000000, kExecutable = 1, kWritableSegment = 2;
constexpr uint32_t kSymbols = 2, kStrings = 3, kRela = 4, kNoBits = 8, kRel = 9, kDynamicSymbols = 11, kProcessorTypes = 0x70000000, kRegisters = 0x70000006;
constexpr uint32_t kWrite = 1, kAlloc = 2, kInstructions = 4;
constexpr uint32_t kGpInRegisters = 20;                                    // ri_gp_value in .reginfo

std::string hex(uint32_t v) { char text[16]; std::snprintf(text, sizeof text, "0x%X", unsigned(v)); return text; }

bool lies_inside(const ElfFile& f, uint32_t offset, uint64_t size) { return offset + size <= f.file.size(); }

// Sections whose bytes somebody will read: loaded ones, tables, and whatever a console's maker put there (types of the processor's range). Debug information that was cut off harms nobody.
bool needs_its_bytes(const ElfSection& s) {
    if (s.type == 0 || s.type == kNoBits || !s.size) return false;
    return (s.flags & kAlloc) || s.type == kSymbols || s.type == kStrings || s.type == kRela || s.type == kRel || s.type == kDynamicSymbols || s.type >= kProcessorTypes;
}

// The text at `offset` of a string table, up to its zero or the end of the table.
bool text_at(const ElfFile& f, const ElfSection& table, uint32_t offset, std::string* out) {
    out->clear();
    if (offset == 0 && table.size == 0) return true;
    const uint8_t* p = table.type == kNoBits ? nullptr : f.bytes(table.offset, table.size);
    if (!p || offset >= table.size) return false;
    const uint8_t* first = p + offset;
    out->assign(reinterpret_cast<const char*>(first), size_t(std::find(first, p + table.size, uint8_t(0)) - first));
    return true;
}
}  // namespace

uint16_t ElfFile::u16(uint32_t at) const {
    if (!lies_inside(*this, at, 2)) return 0;
    return big_endian ? load_guest<uint16_t, true>(&file[at]) : load_guest<uint16_t, false>(&file[at]);
}
uint32_t ElfFile::u32(uint32_t at) const {
    if (!lies_inside(*this, at, 4)) return 0;
    return big_endian ? load_guest<uint32_t, true>(&file[at]) : load_guest<uint32_t, false>(&file[at]);
}
const uint8_t* ElfFile::bytes(uint32_t offset, uint32_t size) const { return lies_inside(*this, offset, size) ? file.data() + offset : nullptr; }

const ElfSection* ElfFile::find(const char* name) const {
    for (const ElfSection& s : sections) if (s.name == name) return &s;
    return nullptr;
}

// Every type of section with this shape: SHT_REL, SHT_RELA (its addends are left out: in a linked file the words have them already), and the PSP's own.
std::vector<ElfRelocation> ElfFile::relocations(const ElfSection& s) const {
    std::vector<ElfRelocation> list;
    if (s.type == kNoBits || !bytes(s.offset, s.size)) return list;
    const uint32_t each = s.entsize >= 8 ? s.entsize : s.type == kRela ? 12 : 8;
    list.reserve(s.size / each);
    for (uint32_t n = 0; n < s.size / each; ++n) list.push_back({u32(s.offset + n * each), u32(s.offset + n * each + 4)});
    return list;
}

bool ElfFile::parse(const uint8_t* data, size_t length, ElfFile* out, std::string* error) {
    const auto fail = [&](const std::string& text) { if (error) *error = text; return false; };
    if (!data || length < kHeaderSize) return fail("not an ELF file: shorter than the header of one");
    if (std::memcmp(data, "\x7F" "ELF", 4) != 0) return fail("not an ELF file");
    if (length > 0xFFFFFFFFu) return fail("an ELF file of more than 4 GiB");
    if (data[4] != 1) return fail("not a 32-bit ELF file");
    if (data[5] != 1 && data[5] != 2) return fail("an ELF file of no known byte order");
    ElfFile f;
    f.big_endian = data[5] == 2;
    f.file.assign(data, data + length);
    f.type = f.u16(16);
    f.machine = f.u16(18);
    f.entry = f.u32(24);
    f.flags = f.u32(36);
    if (f.machine != kMachineMips) return fail("an ELF file for another processor (machine " + std::to_string(f.machine) + ", MIPS is 8)");

    // ---- section headers. A file with more than 0xFF00 of them keeps the counts in the first one.
    const uint32_t table = f.u32(32), each = f.u16(46);
    uint32_t count = f.u16(48), names = f.u16(50), segments_in_first = 0;
    if (table && !count && each >= kSectionSize && lies_inside(f, table, kSectionSize) && f.u32(table + 4) == 0 && f.u32(table + 20) >= kLastSection) count = f.u32(table + 20);
    if (!table) count = 0;
    std::vector<uint32_t> name_offsets;
    if (count) {
        if (each < kSectionSize) return fail("section headers of " + std::to_string(each) + " bytes");
        if (!lies_inside(f, table, uint64_t(count) * each)) return fail("the section headers lie outside the file");
        if (names == kSectionElsewhere) names = f.u32(table + 24);
        segments_in_first = f.u32(table + 28);
        f.sections.resize(count);
        name_offsets.resize(count);
        for (uint32_t n = 0; n < count; ++n) {
            const uint32_t at = table + n * each;
            ElfSection& s = f.sections[n];
            name_offsets[n] = f.u32(at);
            s.type = f.u32(at + 4); s.flags = f.u32(at + 8); s.addr = f.u32(at + 12); s.offset = f.u32(at + 16); s.size = f.u32(at + 20);
            s.link = f.u32(at + 24); s.info = f.u32(at + 28); s.addralign = f.u32(at + 32); s.entsize = f.u32(at + 36);
        }
        if (names >= count) return fail("the names of the sections are in section " + std::to_string(names) + ", which does not exist");
        for (uint32_t n = 0; n < count; ++n) {
            ElfSection& s = f.sections[n];
            if (names && !text_at(f, f.sections[names], name_offsets[n], &s.name)) return fail("the name of section " + std::to_string(n) + " lies outside the file");
            if (needs_its_bytes(s) && !lies_inside(f, s.offset, s.size)) return fail("section " + std::to_string(n) + " (" + s.name + ") lies outside the file");
        }
    }

    // ---- program headers
    const uint32_t first = f.u32(28), stride = f.u16(42);
    uint32_t segments = f.u16(44);
    if (segments == 0xFFFF && !f.sections.empty()) segments = segments_in_first;
    if (!first) segments = 0;
    if (segments) {
        if (stride < kSegmentSize) return fail("program headers of " + std::to_string(stride) + " bytes");
        if (!lies_inside(f, first, uint64_t(segments) * stride)) return fail("the program headers lie outside the file");
        for (uint32_t n = 0; n < segments; ++n) {
            const uint32_t at = first + n * stride;
            const ElfSegment s{f.u32(at), f.u32(at + 4), f.u32(at + 8), f.u32(at + 12), f.u32(at + 16), f.u32(at + 20), f.u32(at + 24), f.u32(at + 28)};
            if ((s.type == kLoad || s.type >= kProcessorTypes) && !lies_inside(f, s.offset, s.filesz)) return fail("segment " + std::to_string(n) + " lies outside the file");
            f.segments.push_back(s);
        }
    }

    // ---- symbols
    for (const ElfSection& s : f.sections) {
        if (s.type != kSymbols) continue;
        const uint32_t size = s.entsize ? s.entsize : kSymbolSize;
        if (size < kSymbolSize) return fail("symbols of " + std::to_string(size) + " bytes");
        if (s.link >= f.sections.size()) return fail("the symbols have no table of names");
        const ElfSection& strings = f.sections[s.link];
        f.symbols.resize(s.size / size);
        for (uint32_t n = 0; n < f.symbols.size(); ++n) {
            const uint32_t at = s.offset + n * size;
            ElfSymbol& y = f.symbols[n];
            y.value = f.u32(at + 4);
            y.size = f.u32(at + 8);
            y.info = f.file[at + 12];
            y.other = f.file[at + 13];
            y.section = f.u16(at + 14);
            if (!text_at(f, strings, f.u32(at), &y.name)) return fail("the name of symbol " + std::to_string(n) + " lies outside the file");
        }
        break;
    }
    *out = std::move(f);
    return true;
}

// ---- a plain ELF as a Program

namespace {
// Programs of the PlayStation 2's vector units, put by Sony's assembler among the sections of the main processor and marked as instructions, which they are, but not of this processor.
bool vector_unit_code(const std::string& name) {
    return name == ".vutext" || name == ".vudata" || name.rfind(".vutext.", 0) == 0 || name.rfind(".vudata.", 0) == 0 || name.rfind(".DVP.overlay", 0) == 0;
}

constexpr uint32_t kNowhere = 0xFFFFFFFF;

// The only section that has this address, or kNowhere: overlays share theirs.
uint32_t only_section(const Program& p, uint32_t address) {
    uint32_t found = kNowhere;
    for (uint32_t n = 0; n < p.sections.size(); ++n) if (address - p.sections[n].address < p.sections[n].size) {
        if (found != kNowhere) return kNowhere;
        found = n;
    }
    return found;
}

// The relocations of one table. The file is linked, so the words hold what they were linked to and the target is read from them; the symbol says in which section it is. Half of an address has to find its
// other half: a high one takes the low one that follows it for the same symbol, and several may share it; a low one uses the last high one of its symbol.
// The pairing is that of N64Recomp's src/elf.cpp (https://github.com/N64Recomp/N64Recomp 598ce2080004a5672d604dceadbda436045307b7, MIT, Copyright (c) 2024 Wiseguy; ../licenses/N64Recomp__N64Recomp.txt).
void take_relocations(const ElfFile& elf, const ElfSection& table, const ElfSection& changed, uint32_t section, const std::vector<uint32_t>& sections, Program* p) {
    struct High { size_t at; uint32_t symbol, half; };
    std::vector<High> waiting;
    std::unordered_map<uint32_t, uint32_t> last_high;                      // by symbol
    const auto add = [&](uint32_t offset, RelocationType type, uint32_t symbol, uint32_t address) {
        const uint16_t home = elf.symbols[symbol].section;
        uint32_t target = home < sections.size() ? sections[home] : kNowhere;
        if (target == kNowhere) target = only_section(*p, address);        // no symbol, or one that is only a number
        if (target == kNowhere) return;
        p->relocations.push_back({section, offset, type, target, address - p->sections[target].address});
    };
    const auto settle = [&](uint32_t symbol, bool low, uint32_t half) {    // the high halves that waited for this symbol
        for (size_t n = 0; n < waiting.size();) {
            if (low && waiting[n].symbol != symbol) { ++n; continue; }
            const uint32_t address = low ? (waiting[n].half << 16) + half : elf.symbols[waiting[n].symbol].value;
            add(uint32_t(waiting[n].at), RelocationType::high16, waiting[n].symbol, address);
            waiting.erase(waiting.begin() + ptrdiff_t(n));
        }
    };
    for (const ElfRelocation& r : elf.relocations(table)) {
        const uint32_t offset = r.offset - changed.addr, symbol = r.info >> 8, type = r.info & 0xFF;
        if (offset >= changed.size || changed.size - offset < 4 || (r.offset & 3) || symbol >= elf.symbols.size()) continue;
        const uint32_t word = elf.u32(changed.offset + offset), low = uint32_t(int32_t(int16_t(word & 0xFFFF)));
        switch (type) {
        case 2: add(offset, RelocationType::abs32, symbol, word); break;
        case 4: add(offset, RelocationType::jump26, symbol, ((r.offset + 4) & 0xF0000000u) | (word & 0x03FFFFFFu) << 2); break;
        case 5:
            waiting.push_back({offset, symbol, word & 0xFFFF});
            last_high[symbol] = word & 0xFFFF;
            break;
        case 6: {
            settle(symbol, true, low);
            const auto high = last_high.find(symbol);
            // without a high half anywhere: the address with these low bits that is closest to the symbol
            const uint32_t upper = high != last_high.end() ? high->second << 16 : (elf.symbols[symbol].value - low + 0x8000u) & 0xFFFF0000u;
            add(offset, RelocationType::low16, symbol, upper + low);
            break;
        }
        default: break;                                                    // nothing that the analysis or the emitter asks for (GPREL16, LITERAL, ...)
        }
    }
    settle(0, false, 0);
}
}  // namespace

bool program_from_elf(const ElfFile& elf, Profile profile, Program* out, std::string* error) {
    const auto fail = [&](const std::string& text) { if (error) *error = text; return false; };
    if (profile == Profile::none || profile >= Profile::count) return fail("an ELF file needs the name of its processor");
    if (elf.big_endian != big_endian(profile)) return fail(std::string("the file is ") + (elf.big_endian ? "big" : "little") + "-endian, and the processor " + profile_name(profile) + " is not");
    if (elf.type == kObjectFile) return fail("an object file (.o): it has to be linked first");

    Program p;
    p.profile = profile;
    p.entry = elf.entry;
    std::vector<uint32_t> sections(elf.sections.size(), kNowhere);         // number in the ELF -> index in p.sections
    for (size_t n = 0; n < elf.sections.size(); ++n) {
        const ElfSection& s = elf.sections[n];
        if (!(s.flags & kAlloc) || !s.type || !s.size) continue;
        ProgramSection q;
        q.name = s.name;
        q.address = s.addr;
        q.size = s.size;
        if (s.type != kNoBits) {
            const uint8_t* b = elf.bytes(s.offset, s.size);
            if (!b) return fail("section " + s.name + " lies outside the file");
            q.bytes.assign(b, b + s.size);
        }
        q.code = (s.flags & kInstructions) && !vector_unit_code(s.name);
        q.writable = (s.flags & kWrite) != 0;
        sections[n] = uint32_t(p.sections.size());
        p.sections.push_back(std::move(q));
    }
    if (p.sections.empty()) {                                              // a file without section headers: what the console itself loads
        for (size_t n = 0; n < elf.segments.size(); ++n) {
            const ElfSegment& s = elf.segments[n];
            if (s.type != kLoad || !s.memsz) continue;
            const uint8_t* b = elf.bytes(s.offset, s.filesz);
            if (!b) return fail("segment " + std::to_string(n) + " lies outside the file");
            if (s.filesz > s.memsz) return fail("segment " + std::to_string(n) + " has " + hex(s.filesz) + " bytes in the file and room for " + hex(s.memsz));
            ProgramSection q;
            q.name = "segment" + std::to_string(n);
            q.address = s.vaddr;
            q.size = s.memsz;
            q.bytes.assign(b, b + s.filesz);
            q.code = (s.flags & kExecutable) != 0;
            q.writable = (s.flags & kWritableSegment) != 0;
            p.sections.push_back(std::move(q));
        }
    }
    if (p.sections.empty()) return fail("nothing in the file is loaded into memory");

    for (const ElfSymbol& y : elf.symbols) {
        const uint8_t kind = y.info & 15;
        if (kind > 2 || y.name.empty()) continue;                          // sections, files, thread-local
        if (y.section >= sections.size() || sections[y.section] == kNowhere) continue;
        const uint32_t section = sections[y.section];
        p.symbols.push_back({y.name, section, y.value - p.sections[section].address, y.size, kind == 2 ? SymbolKind::function : kind == 1 ? SymbolKind::data : SymbolKind::unknown});
    }

    // The global pointer: the linker's symbol, or what it left for the console's loader.
    for (const ElfSymbol& y : elf.symbols) if (y.name == "_gp") { p.gp = y.value; break; }
    if (!p.gp) for (const ElfSection& s : elf.sections) if (s.type == kRegisters && s.size >= kGpInRegisters + 4) { p.gp = elf.u32(s.offset + kGpInRegisters); break; }
    if (!p.gp) for (const ElfSegment& s : elf.segments) if (s.type == kSegmentRegisters && s.filesz >= kGpInRegisters + 4) { p.gp = elf.u32(s.offset + kGpInRegisters); break; }

    for (const ElfSection& s : elf.sections) {
        if ((s.type != kRel && s.type != kRela) || s.info >= sections.size() || sections[s.info] == kNowhere) continue;
        const ElfSection& changed = elf.sections[s.info];
        if (changed.type == kNoBits || s.link >= elf.sections.size() || elf.sections[s.link].type != kSymbols) continue;
        take_relocations(elf, s, changed, sections[s.info], sections, &p);
    }
    *out = std::move(p);
    return true;
}

}  // namespace nue::legacy::mips
