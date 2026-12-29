// The program file: what is read from a good one, that it runs, and that a damaged one is refused whatever is wrong with it.
#include "test_runtime.hpp"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
using Bytes = std::vector<uint8_t>;
constexpr uint32_t kFirst = 52, kSecond = 84, kNote = 0x74, kCode = 0x100;                      // in the assembler's files: two program headers, the note, the code
enum Field : uint32_t { kType = 0, kOffset = 4, kAddress = 8, kInFile = 16, kInMemory = 20 };

void put16(Bytes& f, size_t at, uint32_t v) { f[at] = uint8_t(v >> 8), f[at + 1] = uint8_t(v); }
void put32(Bytes& f, size_t at, uint32_t v) { put16(f, at, v >> 16), put16(f, at + 2, v); }

Assembler program() {                                                   // the sum of 1 to 10, from the segment's second instruction on
    Assembler a(0x3000);
    a.stop(0x3FFF);
    a.i(Op::il, 3, 0);                                                  // 0x3004
    a.i(Op::il, 4, 10);
    const Label loop = a.bound();
    a.i(Op::a, 3, 3, 4);
    a.i(Op::ai, 4, 4, -1);
    a.to(Op::brnz, 4, loop);
    a.stop(0x101);
    a.align(16);
    return a;
}
Bytes good(uint32_t zeros = 0x40) { return program().elf(0x3004, "sum", zeros); }

// As a loader does it: in the order of the list.
void load(const Bytes& file, const SPUElf& elf, uint8_t* ls) {
    for (const SPUSegment& s : elf.segments) {
        if (s.type == 1) std::memcpy(ls + s.address, file.data() + s.offset, s.size);
        if (s.type == 2) std::memset(ls + s.address, int(s.fill), s.size);
    }
}
// What a loader may rely on without a look of its own.
bool sound(const Bytes& file, const SPUElf& elf) {
    bool copies = false;
    for (const SPUSegment& s : elf.segments) {
        if (s.type != 1 && s.type != 2 && s.type != 4) return false;
        if (s.type != 2 && (s.offset > file.size() || s.size > file.size() - s.offset)) return false;
        if (s.type != 4 && (s.size == 0 || s.address > kLocalStore || s.size > kLocalStore - s.address)) return false;
        copies = copies || s.type == 1;
    }
    return copies && elf.entry < kLocalStore && elf.entry % 4 == 0 && elf.name[32] == 0;
}
bool refused(const Bytes& file) {                                       // and nothing of it is left in the result
    SPUElf elf;
    elf.entry = 0x1234, elf.segments.resize(3), elf.name[0] = 'x';
    return !read_elf(file, elf) && elf.entry == 0 && elf.segments.empty() && elf.name[0] == 0 && elf_size(file) == 0;
}
}  // namespace

TEST_CASE(a_good_one) {
    const Bytes file = good();
    const uint32_t size = uint32_t(program().bytes().size());
    SPUElf elf;
    CHECK(read_elf(file, elf) && sound(file, elf));
    CHECK_EQ(elf.entry, 0x3004u);
    CHECK_STR(elf.name, "sum");
    CHECK_EQ(elf.segments.size(), size_t(3));
    if (elf.segments.size() != 3) return;
    const SPUSegment &copy = elf.segments[0], &fill = elf.segments[1], &note = elf.segments[2];
    CHECK(copy.type == 1 && copy.address == 0x3000 && copy.size == size && copy.offset == kCode);
    CHECK(fill.type == 2 && fill.address == 0x3000 + size && fill.size == 0x40 && fill.fill == 0);
    CHECK(note.type == 4 && note.size == 32 && note.offset == kNote + 0x14);
    CHECK_EQ(elf_size(file), file.size());

    auto s = std::make_unique<Spu>();                                   // it runs, in a local store that was not empty
    std::memset(s->ls, 0xEE, kLocalStore);
    load(file, elf, s->ls);
    CHECK(s->run(elf.entry) == kStopped);
    CHECK_EQ(s->word(3), 55u);
    CHECK(s->machine.stops == std::vector<uint32_t>{0x101});
    CHECK(s->ls[0x3000 + size] == 0 && s->ls[0x3000 + size + 0x3F] == 0 && s->ls[0x3000 + size + 0x40] == 0xEE && s->ls[0x2FFF] == 0xEE);

    CHECK(read_elf(good(0), elf) && elf.segments.size() == 2);          // nothing to fill
}

TEST_CASE(damaged) {
    struct Row { const char* what; void (*spoil)(Bytes&); };
    const Row rows[] = {
        {"nothing at all", [](Bytes& f) { f.clear(); }},
        {"no ELF", [](Bytes& f) { f[0] = 0; }},
        {"64 bits", [](Bytes& f) { f[4] = 2; }},
        {"little-endian", [](Bytes& f) { f[5] = 1; }},
        {"an object file", [](Bytes& f) { put16(f, 16, 1); }},
        {"for the PPU", [](Bytes& f) { put16(f, 18, 21); }},
        {"entry behind the local store", [](Bytes& f) { put32(f, 24, 0x40000); }},
        {"entry between two words", [](Bytes& f) { put32(f, 24, 0x3002); }},
        {"size of a program header", [](Bytes& f) { put16(f, 42, 56); }},
        {"headers outside", [](Bytes& f) { put32(f, 28, uint32_t(f.size()) - 40); }},
        {"headers far outside", [](Bytes& f) { put32(f, 28, 0xFFFFFFF0); }},
        {"too many headers", [](Bytes& f) { put16(f, 44, 0xFFFF); }},
        {"no headers", [](Bytes& f) { put16(f, 44, 0); }},
        {"only the note", [](Bytes& f) { put32(f, 28, kSecond), put16(f, 44, 1); }},
        {"another type", [](Bytes& f) { put32(f, kSecond + kType, 6); }},
        {"a type of 0", [](Bytes& f) { put32(f, kSecond + kType, 0); }},
        {"bytes outside", [](Bytes& f) { put32(f, kFirst + kOffset, uint32_t(f.size()) - 4); }},
        {"bytes far outside", [](Bytes& f) { put32(f, kFirst + kOffset, 0xFFFFFFF0); }},
        {"more in the file than in memory", [](Bytes& f) { put32(f, kFirst + kInMemory, 4); }},
        {"behind the local store", [](Bytes& f) { put32(f, kFirst + kAddress, 0x40000); }},
        {"over the end of the local store", [](Bytes& f) { put32(f, kFirst + kAddress, 0x3FFF0); }},
        {"an address far away", [](Bytes& f) { put32(f, kFirst + kAddress, 0xFFFFFFF0); }},
        {"too much memory", [](Bytes& f) { put32(f, kFirst + kInMemory, 0xFFFFFFFF); }},
        {"a note outside", [](Bytes& f) { put32(f, kSecond + kOffset, uint32_t(f.size()) - 0x33); }},
        {"no bytes", [](Bytes& f) { put32(f, kFirst + kInFile, 0); }},
    };
    for (const Row& row : rows) {
        Bytes file = good();
        row.spoil(file);
        if (!refused(file)) { std::printf("  FAIL %s: accepted\n", row.what); ++nue_test::failures(); }
        ++nue_test::checks();
    }
}

TEST_CASE(cut_off) {                                                    // at every length: the code is the last thing in it, so each byte is needed
    const Bytes file = good();
    int accepted = 0;
    for (size_t n = 0; n < file.size(); ++n) accepted += !refused(Bytes(file.begin(), file.begin() + ptrdiff_t(n)));
    CHECK_EQ(accepted, 0);
}

// Whatever the bytes say: what is accepted can be loaded without a look of its own.
TEST_CASE(any_bytes) {
    const Bytes file = good();
    uint32_t x = 0x9E3779B9;
    const auto next = [&x] { x ^= x << 13, x ^= x >> 17, x ^= x << 5; return x; };
    int accepted = 0, unsound = 0, longer = 0;
    for (int n = 0; n < 200000; ++n) {
        Bytes f = file;
        const uint32_t changes = 1 + next() % 3;
        for (uint32_t k = 0; k < changes; ++k) f[next() % (kNote + 0x34)] = next() % 4 ? uint8_t(next() >> 9) : uint8_t(next() % 2 ? 0xFF : 0);
        SPUElf elf;
        const bool ok = read_elf(f, elf);
        accepted += ok;
        unsound += ok ? !sound(f, elf) : !elf.segments.empty();
        const size_t size = elf_size(f);
        longer += size > f.size() || (size != 0) != ok;
    }
    CHECK(accepted > 1000 && accepted < 199000);
    CHECK_EQ(unsound, 0);
    CHECK_EQ(longer, 0);
}

TEST_CASE(overlays) {                                                   // two segments at one address: the later one lies on top
    Bytes file = good(0);
    const uint32_t more = uint32_t(file.size());
    for (const uint8_t b : {1, 2, 3, 4}) file.push_back(b);
    put32(file, kSecond + kType, 1), put32(file, kSecond + kOffset, more), put32(file, kSecond + kAddress, 0x3000), put32(file, kSecond + kInFile, 4), put32(file, kSecond + kInMemory, 4);
    SPUElf elf;
    CHECK(read_elf(file, elf) && elf.segments.size() == 2 && elf.name[0] == 0);
    auto s = std::make_unique<Spu>();
    load(file, elf, s->ls);
    CHECK_EQ(spu_word(spu_load(s->ls, 0x3000), 0), 0x01020304u);
    CHECK(s->run(elf.entry) == kStopped && s->word(3) == 55);
}

TEST_CASE(only_zeros) {                                                 // a segment without bytes may name any place of the file: there is nothing to read
    Bytes file = good(0);
    put32(file, kSecond + kType, 1), put32(file, kSecond + kOffset, 0xFFFFFF00), put32(file, kSecond + kAddress, 0x8000), put32(file, kSecond + kInFile, 0), put32(file, kSecond + kInMemory, 0x1000);
    SPUElf elf;
    CHECK(read_elf(file, elf) && elf.segments.size() == 2);
    if (elf.segments.size() == 2) CHECK(elf.segments[1].type == 2 && elf.segments[1].address == 0x8000 && elf.segments[1].size == 0x1000);
    CHECK_EQ(elf_size(file), file.size());
    put32(file, kSecond + kInMemory, 0);                                // nor to fill
    CHECK(read_elf(file, elf) && elf.segments.size() == 1);
    put32(file, kSecond + kAddress, kLocalStore);                       // a piece of no size at the very end
    CHECK(read_elf(file, elf) && elf.segments.size() == 1);
}

TEST_CASE(notes) {
    SPUElf elf;
    Bytes file = program().elf(0x3004, "a name of thirty-one characters");
    CHECK(read_elf(file, elf));
    CHECK_STR(elf.name, "a name of thirty-one characters");
    file[kNote + 0x14 + 31] = '!';                                      // the note's 32 bytes full, without a zero
    CHECK(read_elf(file, elf));
    CHECK_STR(elf.name, "a name of thirty-one characters!");
    file[kNote + 12] = 'X';                                             // a note of something else: no name, but a program
    CHECK(read_elf(file, elf) && elf.name[0] == 0 && elf.segments.size() == 2);
    file = good(0);
    put32(file, kSecond + kInFile, 0x33);                               // too short for a name
    CHECK(read_elf(file, elf) && elf.name[0] == 0 && elf.segments.size() == 1);
}

TEST_CASE(where_it_ends) {
    const Bytes file = good();
    Bytes more = file;
    more.insert(more.end(), 1000, 0xCC);                                // inside a PPU image, with other data behind it
    CHECK_EQ(elf_size(more), file.size());

    // Three sections behind the program: the empty one, one with 0x20 bytes that no program header names, one that has no bytes in the file.
    Bytes whole = file;
    const uint32_t names = uint32_t(whole.size()), table = names + 0x20;
    whole.resize(table + 3 * 40);
    put32(whole, 32, table), put16(whole, 46, 40), put16(whole, 48, 3);
    put32(whole, table + 40 + 4, 3), put32(whole, table + 40 + 16, names), put32(whole, table + 40 + 20, 0x20);
    put32(whole, table + 80 + 4, 8), put32(whole, table + 80 + 16, names), put32(whole, table + 80 + 20, 0x10000);
    const size_t all = whole.size();
    CHECK_EQ(elf_size(whole), all);
    whole.insert(whole.end(), 0x100, 0xCC);
    CHECK_EQ(elf_size(whole), all);
    put32(whole, table + 40 + 16, uint32_t(all));                       // the section lies behind the table
    CHECK_EQ(elf_size(whole), all + 0x20);
    put32(whole, table + 40 + 16, 0xFFFFFFF0);                          // a section that is nowhere does not count
    CHECK_EQ(elf_size(whole), all);
    whole[table] = 1;                                                   // the table of a file that was stripped, and something else in its place
    CHECK_EQ(elf_size(whole), file.size());
    put32(whole, 32, 0xFFFFFF00);
    CHECK_EQ(elf_size(whole), file.size());
}

TEST_MAIN_BEGIN
RUN(a_good_one);
RUN(damaged);
RUN(cut_off);
RUN(any_bytes);
RUN(overlays);
RUN(only_zeros);
RUN(notes);
RUN(where_it_ends);
TEST_MAIN_END
