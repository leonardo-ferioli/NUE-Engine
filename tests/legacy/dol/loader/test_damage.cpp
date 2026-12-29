// Files with random damage: whatever a reader takes must be whole in itself, so that nothing that uses the result reads or writes outside.
#include "disc_files.hpp"
#include "nue_test.h"

#include <string_view>

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
constexpr uint32_t kRounds = 6000;

struct Random {
    uint32_t v;
    uint32_t operator()(uint32_t below) {
        v = v * 1664525u + 1013904223u;
        return uint32_t(uint64_t(v) * below >> 32);
    }
};
// One to four changes: a byte, a bit, or a whole word of a kind that is likely to hurt.
Bytes damage(const Bytes& good, Random& random) {
    static constexpr uint32_t kWords[] = {0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFC, 0x00010000};
    Bytes b = good;
    for (uint32_t n = 1 + random(4); n; --n) {
        const uint32_t at = random(uint32_t(b.size()));
        switch (random(3)) {
            case 0: b[at] = uint8_t(random(256)); break;
            case 1: b[at] ^= uint8_t(1u << random(8)); break;
            default: if ((at & ~3u) + 4 <= b.size()) put32(b, at & ~3u, kWords[random(7)]);
        }
    }
    if (random(8) == 0) b.resize(random(uint32_t(b.size())));
    return b;
}

TEST_CASE(dol_files) {
    DolFile f;
    f.text.push_back({0x80003100, pattern(0x40, 1)});
    f.data.push_back({0x80004000, pattern(0x40, 2)});
    f.bss_address = 0x80005000;
    f.bss_size = 0x100;
    f.entry = 0x80003100;
    const Bytes good = f.write();
    Random random{1};
    uint32_t taken = 0, wrong = 0;
    for (uint32_t n = 0; n < kRounds; ++n) {
        const Bytes bad = damage(good, random);
        Dol d;
        if (!parse_dol(bad, d, nullptr)) continue;
        ++taken;
        for (const DolSection& s : d.sections) wrong += uint64_t(s.offset) + s.size > bad.size() || uint64_t(s.address) + s.size > (1ull << 32);
        const ppc::Program p = make_program(bad, d, ppc::Cpu::Gekko, {}, "x");
        wrong += p.bytes(d.entry, 4).empty();
        uint64_t end = 0;                                           // no two sections over each other, the pieces of .bss included
        std::vector<ppc::Section> all = p.sections;
        std::sort(all.begin(), all.end(), [](const ppc::Section& a, const ppc::Section& b) { return a.address < b.address; });
        for (const ppc::Section& s : all) {
            wrong += s.address < end;
            end = uint64_t(s.address) + s.size;
        }
    }
    CHECK(taken > 100 && taken < kRounds);
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(rel_files) {
    RelFile f;
    f.id = 3;
    f.add(pattern(0x40, 3), true);
    f.add(pattern(0x20, 4), false);
    f.add_bss(0x10);
    f.prolog_section = 1;
    for (uint32_t at = 0; at < 0x40; at += 4) f.relocate(at % 8 ? 0 : 3, 1, at + (at % 16 ? 2 : 0), at % 16 ? uint32_t(kAddr16Lo) : uint32_t(kRel24), at % 8 ? 0 : 2, at);
    const Bytes good = f.write();
    Random random{2};
    uint32_t taken = 0, wrong = 0;
    for (uint32_t n = 0; n < kRounds; ++n) {
        const Bytes bad = damage(good, random);
        Rel r;
        std::vector<RelRelocation> all;
        if (!parse_rel(bad, r, nullptr) || !relocations(bad, r, all, nullptr)) continue;
        ++taken;
        for (const RelSection& s : r.sections) wrong += s.offset && uint64_t(s.offset) + s.size > bad.size();
        for (const RelRelocation& a : all) {
            const bool half = a.type >= kAddr16 && a.type <= kAddr16Ha;
            wrong += a.section >= r.sections.size() || !r.sections[a.section].offset || uint64_t(a.offset) + (half ? 2 : 4) > r.sections[a.section].size;
            wrong += a.target_module == r.id && a.target_section >= r.sections.size();
        }
        const ppc::Program p = make_program(bad, r, ppc::Cpu::Gekko, {}, "x");
        wrong += p.sections.size() != r.sections.size() || p.targets.size() + p.pointers.size() != all.size();
        // What the recompiler refuses a program for.
        for (const ppc::Target& t : p.targets) wrong += t.target_section < ppc::kPpcLinked && t.target > p.sections[t.target_section].size;
        for (const ppc::CodePointer& c : p.pointers) wrong += c.target_section < ppc::kPpcLinked && c.target >= p.sections[c.target_section].size;
        for (const ppc::FunctionSeed& s : p.functions) wrong += s.address >= p.sections[s.section].bytes.size();
    }
    CHECK(taken > 100 && taken < kRounds);
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(tables) {
    const TestDisc t;
    const Bytes good = t.fst();
    Random random{3};
    uint32_t taken = 0, wrong = 0;
    for (uint32_t n = 0; n < kRounds; ++n) {
        std::vector<FstEntry> all;
        if (!parse_fst(damage(good, random), 0, all, nullptr)) continue;
        ++taken;
        for (size_t k = 1; k < all.size(); ++k) {
            const FstEntry &e = all[k], &around = all[e.parent];
            wrong += e.parent >= k || !around.directory || k >= around.next || e.next <= k || e.next > around.next;
        }
        const int32_t found = find_entry(all, "data/two.bin");
        wrong += found < -1 || found >= int32_t(all.size());
        std::vector<FstEntry> again;
        wrong += !parse_fst(write_fst(all, 0), 0, again, nullptr) || again.size() != all.size();
    }
    CHECK(taken > 100 && taken < kRounds);
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(headers) {
    const TestDisc t;
    Random random{4};
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < kRounds; ++n) {
        DiscHeader h;
        if (parse_disc_header(damage(t.boot, random), h, nullptr)) wrong += h.dol_offset < 0x2440 || h.fst_offset < 0x2440 || h.fst_size < 12 || h.fst_max_size < h.fst_size || h.fst_max_size > 0x1800000;
    }
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(texts) {
    static constexpr std::string_view kMap =
        "Link map of __start\n.text section layout\n  Starting        Virtual  File\n  address  Size   address  offset\n  -----\n  00000000 000050 800034e0 000002c0  4 memcpy \truntime.a mem.o\n"
        "  00000010 000000 800034f0 000002d0    copy (entry of memcpy) \truntime.a mem.o\n  UNUSED   000024 ........ ........    memccpy runtime.a mem.o\n\nLinker generated symbols:\n  _SDA_BASE_ 80012340\n";
    static constexpr std::string_view kList = "80003100 120 __start\nmain = .text:0x80003200; // type:function size:0x20\n# more\n80003300 end\n";
    Random random{5};
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < kRounds; ++n) {
        std::vector<Symbol> all;
        const Bytes map = damage(Bytes(kMap.begin(), kMap.end()), random), list = damage(Bytes(kList.begin(), kList.end()), random);
        if (parse_map({reinterpret_cast<const char*>(map.data()), map.size()}, all, nullptr)) wrong += all.empty() || all[0].name.empty();
        if (parse_symbols({reinterpret_cast<const char*>(list.data()), list.size()}, all, nullptr)) for (const Symbol& s : all) wrong += s.name.empty();
    }
    CHECK_EQ(wrong, 0u);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(dol_files);
RUN(rel_files);
RUN(tables);
RUN(headers);
RUN(texts);
TEST_MAIN_END
