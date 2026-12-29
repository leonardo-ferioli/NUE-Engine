// A REL that the test writes: its header in the three versions, its relocations of every kind, and what a damaged one gives.
#include "nue_test.h"
#include "writers.hpp"

#include <cstddef>

using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
constexpr uint32_t kText = 1, kData = 2, kBss = 3, kMore = 4, kId = 5;

RelFile module(uint32_t version = 3) {
    RelFile r;
    r.id = kId;
    r.version = version;
    r.add(Bytes(0x40), true);
    r.add(Bytes(0x20), false);
    r.add_bss(0x30);
    r.add(Bytes(0x10), true);
    r.prolog_section = kText;
    r.prolog = 0;
    r.epilog_section = kText;
    r.epilog = 0x3C;
    r.unresolved_section = kMore;
    r.unresolved = 8;
    r.relocate(0, kText, 0x08, kRel24, 0, 0x80003100);
    r.relocate(0, kData, 0x04, kAddr32, 0, 0x80006000);
    r.relocate(kId, kText, 0x0A, kAddr16Ha, kData, 0x10);
    r.relocate(kId, kText, 0x0E, kAddr16Lo, kData, 0x10);
    r.relocate(kId, kMore, 0x00, kRel14, kMore, 0x08);
    return r;
}
bool parses(const Bytes& file, std::string* error = nullptr) {
    Rel r;
    return parse_rel(file, r, error);
}
bool lists(const Bytes& file, std::string* error = nullptr) {
    Rel r;
    std::vector<RelRelocation> all;
    return parse_rel(file, r, error) && relocations(file, r, all, error);
}
Bytes with(const Bytes& file, size_t at, uint32_t value) {
    Bytes f = file;
    put32(f, at, value);
    return f;
}
bool equal(const RelRelocation& a, const RelRelocation& b) {
    return a.type == b.type && a.section == b.section && a.offset == b.offset && a.target_module == b.target_module && a.target_section == b.target_section && a.addend == b.addend;
}

TEST_CASE(header) {
    for (uint32_t version = 1; version <= 3; ++version) {
        const Bytes file = module(version).write();
        Rel r;
        std::string error;
        CHECK(parse_rel(file, r, &error));
        CHECK_STR(error.c_str(), "");
        CHECK(r.id == kId && r.version == version && r.bss_size == 0x30 && r.sections.size() == 5 && r.imports.size() == 2);
        CHECK(r.align == (version >= 2 ? 32u : 0u) && r.bss_align == (version >= 2 ? 8u : 0u));
        CHECK_EQ(r.fix_size != 0, version == 3);
        if (r.sections.size() != 5) continue;
        CHECK(r.sections[0].size == 0 && !r.sections[0].execute);
        CHECK(r.sections[kText].size == 0x40 && r.sections[kText].execute && r.sections[kText].offset % 32 == 0);
        CHECK(r.sections[kData].size == 0x20 && !r.sections[kData].execute);
        CHECK(r.sections[kBss].size == 0x30 && r.sections[kBss].offset == 0);
        CHECK(r.prolog.section == kText && r.prolog.offset == 0 && r.epilog.section == kText && r.epilog.offset == 0x3C && r.unresolved.section == kMore && r.unresolved.offset == 8);
        CHECK(r.imports[0].module == 0 && r.imports[1].module == kId);
    }
    // A module without a prolog, without imports and without .bss is one, too.
    RelFile small;
    small.add(Bytes(4), true);
    Rel r;
    CHECK(parse_rel(small.write(), r, nullptr) && r.prolog.section == 0 && r.imports.empty() && r.bss_size == 0);
}

TEST_CASE(damaged_header) {
    const Bytes good = module().write();
    const uint32_t table = get32(good, 0x10), imports = get32(good, 0x28), size = uint32_t(good.size());
    const struct { const char* what; size_t at; uint32_t value; } all[] = {
        {"no number", 0x00, 0}, {"linked", 0x04, 0x80500000}, {"linked", 0x08, 0x80500000}, {"no sections", 0x0C, 0}, {"too many sections", 0x0C, 257},
        {"a table that ends behind the file", 0x0C, 256}, {"a table in the header", 0x10, 0x20}, {"a table outside", 0x10, size}, {"a table outside", 0x10, 0xFFFFFFF8},
        {"version 0", 0x1C, 0}, {"version 4", 0x1C, 4}, {"another size of .bss", 0x20, 0x40}, {"imports outside", 0x28, size}, {"half an import", 0x2C, 12}, {"imports without end", 0x2C, 0xFFFFFFF8},
        {"a prolog outside", 0x34, 0x40}, {"a prolog between instructions", 0x34, 2}, {"an epilog outside", 0x38, 0xFFFFFFFC}, {"an unresolved outside", 0x3C, 0x10},
        {"a prolog in data", 0x30, 0x02010400}, {"a prolog in no section", 0x30, 0x05010400}, {"its .bss is known", 0x30, 0x01010403},
        {"a section in the header", table + kData * 8, 0x40}, {"a section outside", table + kData * 8, size - 4}, {"a section larger than the file", table + kData * 8 + 4, size},
        {"code on a halfword", table + kText * 8, get32(good, table + kText * 8) + 2}, {"two .bss", table + kData * 8, 0}, {"no .bss", table + kBss * 8 + 4, 0},
        {".bss is section 0", table + 4, 0x30}, {"a section without bytes outside", table, 0xFFFFFFF0}, {"relocations in the header", imports + 4, 0x10}, {"relocations outside", imports + 4, size - 4},
    };
    for (const auto& d : all) {
        std::string error;
        const bool parsed = parses(with(good, d.at, d.value), &error);
        if (parsed) std::printf("  taken: %s\n", d.what);
        CHECK(!parsed && error.starts_with("REL: "));
    }
    for (size_t n = 0; n < imports + 16; ++n) CHECK(!parses(Bytes(good.begin(), good.begin() + std::ptrdiff_t(n))));
}

// Every type, at a place of its own; what writes nothing is not in the result, but the places behind it count from it.
TEST_CASE(every_type) {
    RelFile f;
    f.id = kId;
    f.add(Bytes(0x20040), true);
    f.add(Bytes(0x40), false);
    auto& l = f.list(7);
    using E = RelFile::Entry;
    for (const E& e : {E{0x1234, kSection, kText, 0}, E{0, kAddr32, 1, 0x11}, E{4, kAddr24, 2, 0x12}, E{6, kAddr16, 3, 0x13}, E{4, kAddr16Lo, 4, 0x14}, E{4, kAddr16Hi, 5, 0x15}, E{4, kAddr16Ha, 6, 0x16},
                       E{2, kAddr14, 7, 0x17}, E{4, kAddr14Taken, 8, 0x18}, E{4, kAddr14NotTaken, 9, 0x19}, E{4, kRel24, 10, 0x1A}, E{4, kRel14, 11, 0x1B}, E{4, kRel14Taken, 12, 0x1C},
                       E{4, kRel14NotTaken, 13, 0x1D}, E{4, kNone, 0, 0}, E{4, kRel24, 14, 0x1E}, E{4, kMarkRef, 9, 9}, E{4, kRel24, 15, 0x1F}, E{0xFFFF, kNop, 0, 0}, E{0xFFC1, kRel24, 16, 0x20},
                       E{8, kSection, kData, 0}, E{4, kAddr32, 17, 0x21}, E{0, kAddr32, 18, 0x22}, E{2, kSection, kText, 0}, E{8, kAddr32, 19, 0x23}})
        l.push_back(e);
    const Bytes file = f.write();
    Rel r;
    std::vector<RelRelocation> all;
    std::string error;
    CHECK(parse_rel(file, r, &error) && relocations(file, r, all, &error));
    CHECK_STR(error.c_str(), "");
    const RelRelocation expected[] = {
        {kAddr32, 1, 0x00, 7, 1, 0x11}, {kAddr24, 1, 0x04, 7, 2, 0x12}, {kAddr16, 1, 0x0A, 7, 3, 0x13}, {kAddr16Lo, 1, 0x0E, 7, 4, 0x14}, {kAddr16Hi, 1, 0x12, 7, 5, 0x15},
        {kAddr16Ha, 1, 0x16, 7, 6, 0x16}, {kAddr14, 1, 0x18, 7, 7, 0x17}, {kAddr14Taken, 1, 0x1C, 7, 8, 0x18}, {kAddr14NotTaken, 1, 0x20, 7, 9, 0x19}, {kRel24, 1, 0x24, 7, 10, 0x1A},
        {kRel14, 1, 0x28, 7, 11, 0x1B}, {kRel14Taken, 1, 0x2C, 7, 12, 0x1C}, {kRel14NotTaken, 1, 0x30, 7, 13, 0x1D}, {kRel24, 1, 0x38, 7, 14, 0x1E}, {kRel24, 1, 0x40, 7, 15, 0x1F},
        {kRel24, 1, 0x20000, 7, 16, 0x20}, {kAddr32, 2, 0x04, 7, 17, 0x21}, {kAddr32, 2, 0x04, 7, 18, 0x22}, {kAddr32, 1, 0x08, 7, 19, 0x23},
    };
    CHECK_EQ(all.size(), std::size(expected));
    for (size_t n = 0; n < std::size(expected) && n < all.size(); ++n) {
        if (!equal(all[n], expected[n])) std::printf("  relocation %zu: type %u at %X of section %u\n", n, all[n].type, all[n].offset, all[n].section);
        CHECK(equal(all[n], expected[n]));
    }
}

TEST_CASE(several_lists) {
    RelFile f = module();
    f.lists.push_back({0, {{0, kSection, kText, 0}, {0, kAddr32, 0, 0x99}}});      // a second list of the program: the console never gets to it
    const Bytes file = f.write();
    Rel r;
    std::vector<RelRelocation> all;
    CHECK(parse_rel(file, r, nullptr) && r.imports.size() == 3 && relocations(file, r, all, nullptr));
    CHECK_EQ(all.size(), size_t(5));
    if (all.size() != 5) return;
    CHECK(equal(all[0], {kRel24, kText, 8, 0, 0, 0x80003100}));
    CHECK(equal(all[1], {kAddr32, kData, 4, 0, 0, 0x80006000}));
    CHECK(equal(all[2], {kAddr16Ha, kText, 0x0A, kId, kData, 0x10}));
    CHECK(equal(all[4], {kRel14, kMore, 0, kId, kMore, 8}));
}

TEST_CASE(damaged_relocations) {
    CHECK(lists(module().write()));
    const auto refused = [](const char* what, std::initializer_list<RelFile::Entry> entries, uint32_t from = 7) {
        RelFile f = module();
        f.lists.clear();
        f.list(from) = entries;
        std::string error;
        const bool taken = lists(f.write(), &error);
        if (taken) std::printf("  taken: %s\n", what);
        CHECK(!taken && error.starts_with("REL: module 5: "));
    };
    refused("no section", {{0, kAddr32, 1, 0}});
    refused("section 5 of 5", {{0, kSection, 5, 0}, {0, kAddr32, 1, 0}});
    refused("in .bss", {{0, kSection, kBss, 0}, {0, kAddr32, 1, 0}});
    refused("in a section that is not used", {{0, kSection, 0, 0}, {0, kAddr32, 1, 0}});
    refused("a word behind the end", {{0, kSection, kMore, 0}, {0x10, kAddr32, 1, 0}});
    refused("a word over the end", {{0, kSection, kMore, 0}, {0x0E, kAddr32, 1, 0}});
    refused("a halfword behind the end", {{0, kSection, kMore, 0}, {0x10, kAddr16, 1, 0}});
    refused("a type there is not", {{0, kSection, kMore, 0}, {0, 14, 1, 0}});
    refused("a type there is not", {{0, kSection, kMore, 0}, {0, 200, 1, 0}});
    refused("a section of its own that there is not", {{0, kSection, kMore, 0}, {0, kAddr32, 5, 0}}, kId);

    // A list without its end: the file ends first.
    const Bytes good = module().write();
    CHECK(get32(good, good.size() - 8) == uint32_t(kEnd) << 8);
    CHECK(!lists(Bytes(good.begin(), good.end() - 8)));
    Bytes open = good;
    put32(open, open.size() - 8, uint32_t(kNop) << 8);
    CHECK(!lists(open));

    RelFile last = module();                                        // a halfword and a word may be the last ones of their section
    last.lists.clear();
    last.list(7) = {{0, kSection, kMore, 0}, {0x0C, kAddr32, 1, 0}, {2, kAddr16, 1, 0}};
    CHECK(lists(last.write()));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(header);
RUN(damaged_header);
RUN(every_type);
RUN(several_lists);
RUN(damaged_relocations);
TEST_MAIN_END
