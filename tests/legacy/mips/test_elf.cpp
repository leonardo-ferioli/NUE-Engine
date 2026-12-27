// The ELF reader: files that the test builds in both byte orders, what a Program takes from them, and files that are cut short or damaged. The expected values are those that the test put in.
#include "elf_builder.hpp"
#include "nue_legacy/mips/elf.hpp"
#include "nue_test.h"

using namespace nue::legacy::mips;
using test::ElfBuilder;

namespace {
constexpr uint32_t kText = 0x80010000, kData = 0x80028000, kGp = 0x80030000;
enum : uint32_t { kProgbits = 1, kNobits = 8, kWrite = 1, kAlloc = 2, kExec = 4 };
constexpr uint8_t kObject = 0x11, kFunction = 0x12, kSectionSymbol = 0x03, kLocalLabel = 0x00;

struct Sample { ElfBuilder elf; uint32_t text, data, bss, vector; };

Sample sample(bool big) {
    Sample s{ElfBuilder(big), 0, 0, 0, 0};
    ElfBuilder& e = s.elf;
    e.entry = kText + 0x10;
    s.text = e.section(".text", kProgbits, kAlloc | kExec, kText, e.words({
        0x3C018003, 0x3C028003,                    // lui at, 0x8003; lui v0, 0x8003           two high halves for one low half
        0x24218010, 0x24428014,                    // addiu at, at, -0x7FF0; addiu v0, v0, -0x7FEC
        0x0C004008, 0x00000000,                    // jal 0x80010020
        0x03E00008, 0x00000000,                    // jr ra
        0x03E00008, 0x00000000}));                 // callee: jr ra
    s.data = e.section(".data", kProgbits, kAlloc | kWrite, kData, e.words({1, kText + 0x20, 3, 4, 5, 6}));
    s.bss = e.section(".bss", kNobits, kAlloc | kWrite, kData + 0x18, {}, 0x100);
    s.vector = e.section(".vutext", kProgbits, kAlloc | kExec, 0x80040000, e.words({0x000002FF, 0x8000033C}));
    e.section(".comment", kProgbits, 0, 0, {'a', 'b', 'c', 0});
    const uint32_t whole_text = e.symbol("", kText, 0, kSectionSymbol, uint16_t(s.text));
    const uint32_t numbers = e.symbol("numbers", kData, 24, kObject, uint16_t(s.data));
    const uint32_t callee = e.symbol("callee", kText + 0x20, 8, kFunction, uint16_t(s.text));
    e.symbol("start", kText + 0x10, 0, kFunction, uint16_t(s.text));
    e.symbol("inside", kText + 0x18, 0, kLocalLabel, uint16_t(s.text));
    e.symbol("_gp", kGp, 0, 0x10, 0xFFF1);
    e.relocation(s.text, kText + 0x00, 5, numbers);
    e.relocation(s.text, kText + 0x04, 5, numbers);
    e.relocation(s.text, kText + 0x08, 6, numbers);
    e.relocation(s.text, kText + 0x0C, 6, numbers);
    e.relocation(s.text, kText + 0x10, 4, callee);
    e.relocation(s.data, kData + 0x04, 2, whole_text);
    e.segment(1, 5, s.text, 0x28);
    return s;
}

bool holds(const Program& p, uint32_t section, uint32_t offset, RelocationType type, uint32_t target, uint32_t target_offset) {
    for (const ProgramRelocation& r : p.relocations)
        if (r.section == section && r.offset == offset && r.type == type) return r.target_section == target && r.target_offset == target_offset;
    return false;
}
}  // namespace

TEST_CASE(tables) {
    for (const bool big : {false, true}) for (const bool first : {false, true}) {
        Sample s = sample(big);
        s.elf.headers_first = first;
        const std::vector<uint8_t> file = s.elf.finish();
        ElfFile elf;
        std::string error;
        CHECK(ElfFile::parse(file.data(), file.size(), &elf, &error));
        CHECK_STR(error.c_str(), "");
        CHECK_EQ(elf.big_endian, big);
        CHECK_EQ(elf.type, 2);
        CHECK_EQ(elf.machine, 8);
        CHECK_EQ(elf.entry, kText + 0x10);
        CHECK_EQ(elf.segments.size(), 1u);
        if (elf.segments.size() == 1) {
            CHECK_EQ(elf.segments[0].vaddr, kText);
            CHECK_EQ(elf.segments[0].filesz, 0x28u);
            CHECK_EQ(elf.u32(elf.segments[0].offset), 0x3C018003u);
        }
        const ElfSection* data = elf.find(".data");
        CHECK(data && data->addr == kData && data->size == 24 && data->flags == (kAlloc | kWrite));
        CHECK(!elf.find(".nothing"));
        if (data) {
            CHECK_EQ(elf.u32(data->offset + 4), kText + 0x20);
            CHECK_EQ(elf.u16(data->offset + (big ? 6 : 4)), 0x20);
        }
        CHECK_EQ(elf.symbols.size(), 7u);
        if (elf.symbols.size() == 7) {
            CHECK_STR(elf.symbols[3].name.c_str(), "callee");
            CHECK_EQ(elf.symbols[3].value, kText + 0x20);
            CHECK_EQ(elf.symbols[3].size, 8u);
            CHECK_EQ(elf.symbols[3].info, kFunction);
            CHECK_EQ(elf.symbols[3].section, s.text);
        }
        const ElfSection* rel = elf.find(".rel.text");
        CHECK(rel != nullptr);
        if (rel) {
            const std::vector<ElfRelocation> list = elf.relocations(*rel);
            CHECK_EQ(list.size(), 5u);
            if (list.size() == 5) { CHECK_EQ(list[4].offset, kText + 0x10); CHECK_EQ(list[4].info, 3u << 8 | 4u); }
        }
        // what lies outside the file is nothing
        const uint32_t size = uint32_t(file.size());
        CHECK_EQ(elf.u32(size - 3), 0u);
        CHECK_EQ(elf.u32(0xFFFFFFFE), 0u);
        CHECK_EQ(elf.u16(size - 1), 0);
        CHECK(!elf.bytes(size - 4, 5) && !elf.bytes(0xFFFFFFFF, 2) && !elf.bytes(4, 0xFFFFFFFF) && elf.bytes(size - 4, 4));
    }
}

TEST_CASE(program) {
    for (const bool big : {false, true}) {
        Sample s = sample(big);
        const std::vector<uint8_t> file = s.elf.finish();
        ElfFile elf;
        std::string error;
        CHECK(ElfFile::parse(file.data(), file.size(), &elf, &error));
        Program p;
        CHECK(!program_from_elf(elf, big ? Profile::r5900 : Profile::vr4300, &p, &error));            // the other byte order
        CHECK(!program_from_elf(elf, Profile::none, &p, &error));
        CHECK(program_from_elf(elf, big ? Profile::vr4300 : Profile::r5900, &p, &error));
        CHECK_EQ(p.entry, kText + 0x10);
        CHECK_EQ(p.gp, kGp);
        CHECK_EQ(p.sections.size(), 4u);
        if (p.sections.size() != 4) continue;
        CHECK_STR(p.sections[0].name.c_str(), ".text");
        CHECK(p.sections[0].code && !p.sections[0].writable && p.sections[0].address == kText && p.sections[0].size == 0x28 && p.sections[0].bytes.size() == 0x28);
        CHECK(!p.sections[1].code && p.sections[1].writable);
        CHECK(!p.sections[2].code && p.sections[2].size == 0x100 && p.sections[2].bytes.empty());
        CHECK_STR(p.sections[3].name.c_str(), ".vutext");
        CHECK(!p.sections[3].code);                                                                    // instructions of another processor
        uint32_t word = 0;
        CHECK(p.read_word(kData + 4, &word) && word == kText + 0x20);
        CHECK(p.read_word(kData + 0x18, &word) && word == 0);

        CHECK_EQ(p.symbols.size(), 4u);                                                                // no section symbol, no _gp: it is in no section
        size_t seen = 0;
        for (const ProgramSymbol& y : p.symbols) {
            if (y.name == "callee") { CHECK(y.section == 0 && y.offset == 0x20 && y.size == 8 && y.kind == SymbolKind::function); ++seen; }
            if (y.name == "numbers") { CHECK(y.section == 1 && y.offset == 0 && y.size == 24 && y.kind == SymbolKind::data); ++seen; }
            if (y.name == "inside") { CHECK(y.section == 0 && y.offset == 0x18 && y.kind == SymbolKind::unknown); ++seen; }
        }
        CHECK_EQ(seen, 3u);

        CHECK_EQ(p.relocations.size(), 6u);
        CHECK(holds(p, 0, 0x00, RelocationType::high16, 1, 0x10));                                     // 0x80030000 - 0x7FF0: the low half has a sign
        CHECK(holds(p, 0, 0x04, RelocationType::high16, 1, 0x10));                                     // shares the low half that follows
        CHECK(holds(p, 0, 0x08, RelocationType::low16, 1, 0x10));
        CHECK(holds(p, 0, 0x0C, RelocationType::low16, 1, 0x14));                                      // uses the high half again
        CHECK(holds(p, 0, 0x10, RelocationType::jump26, 0, 0x20));
        CHECK(holds(p, 1, 0x04, RelocationType::abs32, 0, 0x20));                                      // through the symbol of the section

        Program again;                                                                                 // and it is a Program like any other
        const std::vector<uint8_t> saved = p.save();
        CHECK(Program::load(saved.data(), saved.size(), &again, &error));
        CHECK_EQ(again.relocations.size(), 6u);
    }
}

TEST_CASE(without_sections) {
    Sample s = sample(false);
    s.elf.section_table = false;
    s.elf.segment(1, 6, s.data, 0x118);
    s.elf.segment(4, 4, s.data, 0);                                                                    // a note: nothing to load
    std::vector<uint8_t> file = s.elf.finish();
    ElfFile elf;
    std::string error;
    CHECK(ElfFile::parse(file.data(), file.size(), &elf, &error));
    CHECK(elf.sections.empty() && elf.symbols.empty());
    Program p;
    CHECK(program_from_elf(elf, Profile::r5900, &p, &error));
    CHECK_EQ(p.sections.size(), 2u);
    if (p.sections.size() == 2) {
        CHECK(p.sections[0].code && !p.sections[0].writable && p.sections[0].address == kText);
        CHECK(!p.sections[1].code && p.sections[1].writable && p.sections[1].address == kData && p.sections[1].size == 0x118 && p.sections[1].bytes.size() == 24);
    }
    CHECK_EQ(p.gp, 0u);

    Sample small = sample(false);
    small.elf.section_table = false;
    small.elf.segment(1, 6, small.data, 20);                                                           // less room than bytes
    file = small.elf.finish();
    CHECK(ElfFile::parse(file.data(), file.size(), &elf, &error));
    CHECK(!program_from_elf(elf, Profile::r5900, &p, &error));
}

TEST_CASE(gp_without_a_symbol) {
    for (const bool big : {false, true}) {
        ElfBuilder e(big);
        e.section(".text", kProgbits, kAlloc | kExec, kText, e.words({0x03E00008, 0}));
        e.section(".reginfo", 0x70000006, kAlloc, kText + 0x100, e.words({0xB20001F6, 0, 0, 0, 0, kGp + 0x10}));
        const std::vector<uint8_t> file = e.finish();
        ElfFile elf;
        Program p;
        std::string error;
        CHECK(ElfFile::parse(file.data(), file.size(), &elf, &error));
        CHECK(program_from_elf(elf, big ? Profile::vr4300 : Profile::allegrex, &p, &error));
        CHECK_EQ(p.gp, kGp + 0x10);
    }
}

TEST_CASE(not_this_kind_of_file) {
    ElfFile elf;
    Program p;
    std::string error;
    const auto parse = [&](const std::vector<uint8_t>& f) { error.clear(); return ElfFile::parse(f.data(), f.size(), &elf, &error); };
    CHECK(!ElfFile::parse(nullptr, 0, &elf, &error));
    std::vector<uint8_t> file = sample(false).elf.finish();
    std::vector<uint8_t> other = file;
    other[1] = 'e';
    CHECK(!parse(other) && !error.empty());
    other = file;
    other[4] = 2;                                                                                      // 64 bits
    CHECK(!parse(other) && !error.empty());
    other = file;
    other[5] = 3;
    CHECK(!parse(other) && !error.empty());
    Sample power = sample(true);
    power.elf.machine = 20;                                                                            // PowerPC
    CHECK(!parse(power.elf.finish()) && error.find("20") != std::string::npos);
    Sample object = sample(false);
    object.elf.type = 1;                                                                               // not linked
    CHECK(parse(object.elf.finish()));
    CHECK(!program_from_elf(elf, Profile::r5900, &p, &error));
}

TEST_CASE(cut_short) {
    // Whatever is missing at the end is needed: the section headers, or in the other order the names of the sections.
    for (const bool big : {false, true}) for (const bool first : {false, true}) {
        Sample s = sample(big);
        s.elf.headers_first = first;
        const std::vector<uint8_t> file = s.elf.finish();
        size_t accepted = 0, silent = 0;
        for (size_t n = 0; n < file.size(); ++n) {
            const std::vector<uint8_t> part(file.begin(), file.begin() + ptrdiff_t(n));                // its own block of memory: a read beyond it is a read beyond an allocation
            ElfFile elf;
            std::string error;
            accepted += ElfFile::parse(part.data(), part.size(), &elf, &error);
            silent += error.empty();
        }
        CHECK_EQ(accepted, 0u);
        CHECK_EQ(silent, 0u);
    }
}

TEST_CASE(damaged) {
    // Any byte wrong: accepted or refused, and never read outside the file.
    for (const bool big : {false, true}) {
        Sample s = sample(big);
        const std::vector<uint8_t> file = s.elf.finish();
        size_t refused = 0;
        for (size_t n = 0; n < file.size(); ++n) for (const uint8_t value : {uint8_t(0x00), uint8_t(0x7F), uint8_t(0xFF)}) {
            std::vector<uint8_t> bad = file;
            bad[n] = value;
            ElfFile elf;
            Program p;
            std::string error;
            if (!ElfFile::parse(bad.data(), bad.size(), &elf, &error) || !program_from_elf(elf, big ? Profile::vr4300 : Profile::r5900, &p, &error)) { ++refused; CHECK(!error.empty()); continue; }
            for (const ProgramSection& q : p.sections) CHECK(q.bytes.size() <= q.size);
            for (const ProgramRelocation& r : p.relocations) CHECK(r.section < p.sections.size() && r.target_section < p.sections.size());
        }
        CHECK(refused > 0);

        // one by one: the offsets that matter, sent outside
        for (const uint32_t field : {28u, 32u}) {                                                       // program headers, section headers
            std::vector<uint8_t> bad = file;
            for (uint32_t i = 0; i < 4; ++i) bad[field + i] = i == (big ? 0u : 3u) ? 0x7F : 0xF0;
            ElfFile elf;
            std::string error;
            CHECK(!ElfFile::parse(bad.data(), bad.size(), &elf, &error));
        }
        const auto move = [&](uint32_t section) {                                                      // its bytes to 0x7FF0F0F0
            std::vector<uint8_t> bad = file;
            for (uint32_t i = 0; i < 4; ++i) bad[s.elf.header_of(section) + 16 + i] = i == (big ? 0u : 3u) ? 0x7F : 0xF0;
            ElfFile elf;
            std::string error;
            return ElfFile::parse(bad.data(), bad.size(), &elf, &error);
        };
        CHECK(!move(s.text) && !move(s.data));
        CHECK(move(s.bss));                                                                            // has no bytes in the file
        CHECK(move(s.vector + 1));                                                                     // .comment: nobody loads it
        CHECK(!move(s.vector + 2) && !move(s.vector + 3));                                             // symbols and their names
    }
}

TEST_MAIN_BEGIN
RUN(tables);
RUN(program);
RUN(without_sections);
RUN(gp_without_a_symbol);
RUN(not_this_kind_of_file);
RUN(cut_short);
RUN(damaged);
TEST_MAIN_END
