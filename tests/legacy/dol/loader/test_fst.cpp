// The table of a disc's files: read from bytes that were typed here, written, searched as the console's library does it, and damaged.
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_test.h"
#include "writers.hpp"

#include <cstddef>

using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {

//   0 (root)
//   1   opening.bnr
//   2   data/
//   3     empty/
//   4     maps/
//   5       one.arc
//   6     two.arc
//   7   Data.bin
//   8   data         a file with the name of a directory
Bytes table(unsigned shift) {
    Bytes b = words({0x01000000, 0, 9, 0x00000000, 0x20000u >> shift, 0x1960, 0x0100000C, 0, 7, 0x01000011, 2, 4, 0x01000017, 2, 6, 0x0000001C, 0x28000u >> shift, 5,
                     0x00000024, 0x30000u >> shift, 0, 0x0000002C, 0x38000u >> shift, 0xFFFFFFFF, 0x0000000C, 0x40000u >> shift, 1});
    const char names[] = "opening.bnr\0data\0empty\0maps\0one.arc\0two.arc\0Data.bin";
    b.insert(b.end(), names, names + sizeof names);
    align(b, 4);
    return b;
}
bool parses(const Bytes& b, std::string* error = nullptr) {
    std::vector<FstEntry> all;
    return parse_fst(b, 0, all, error) && !all.empty();
}

TEST_CASE(read_and_written) {
    for (const unsigned shift : {0u, 2u}) {
        std::vector<FstEntry> all;
        std::string error;
        CHECK(parse_fst(table(shift), shift, all, &error));
        CHECK_STR(error.c_str(), "");
        CHECK_EQ(all.size(), size_t(9));
        if (all.size() != 9) return;
        CHECK(all[0].directory && all[0].next == 9 && all[0].name.empty());
        CHECK(!all[1].directory && all[1].name == "opening.bnr" && all[1].offset == 0x20000 && all[1].size == 0x1960 && all[1].parent == 0 && all[1].next == 2);
        CHECK(all[2].directory && all[2].name == "data" && all[2].next == 7 && all[2].parent == 0);
        CHECK(all[3].directory && all[3].name == "empty" && all[3].next == 4 && all[3].parent == 2);
        CHECK(all[4].directory && all[4].next == 6 && all[4].parent == 2);
        CHECK(all[5].name == "one.arc" && all[5].parent == 4 && all[5].offset == 0x28000 && all[5].next == 6);
        CHECK(all[6].name == "two.arc" && all[6].parent == 2 && all[6].size == 0);
        CHECK(all[7].name == "Data.bin" && all[7].parent == 0 && all[7].size == 0xFFFFFFFF && all[7].offset == 0x38000);

        // Written again the names are not shared any more; everything else is the same.
        const Bytes written = write_fst(all, shift);
        CHECK_EQ(written.size() % 4, size_t(0));
        CHECK_EQ(written.size(), table(shift).size() + 8 - 4);
        CHECK_EQ(get32(written, 5 * 12 + 4), 0x28000u >> shift);
        std::vector<FstEntry> again;
        CHECK(parse_fst(written, shift, again, &error) && again.size() == 9);
        for (size_t n = 0; n < again.size(); ++n) {
            const FstEntry &a = all[n], &b = again[n];
            CHECK(a.directory == b.directory && a.name == b.name && a.offset == b.offset && a.size == b.size && a.parent == b.parent && a.next == b.next);
        }
    }
    // Offsets above 4 GB, which only a Wii's table has.
    const FstEntry two[] = {{true, "", 0, 0, 0, 2}, {false, "a", 0x1F0000000, 16, 0, 2}};
    std::vector<FstEntry> all;
    CHECK(parse_fst(write_fst(two, 2), 2, all, nullptr) && all[1].offset == 0x1F0000000);
}

TEST_CASE(searched) {
    std::vector<FstEntry> all;
    CHECK(parse_fst(table(0), 0, all, nullptr));
    const struct { const char* path; int32_t entry; } paths[] = {
        {"", 0}, {"/", 0}, {"opening.bnr", 1}, {"/opening.bnr", 1}, {"OPENING.BNR", 1}, {"data", 2}, {"data/", 2}, {"/DATA/Maps/one.ARC", 5}, {"data/maps", 4}, {"data/two.arc", 6},
        {"data.bin", 7}, {"data/empty", 3}, {"data/empty/", 3}, {".", 0}, {"./data/./maps/.", 4}, {"data/maps/../two.arc", 6}, {"..", 0}, {"data/../../opening.bnr", 1},
        {"data//opening.bnr", 1},                                                       // a second separator leads back to the root
        {"one.arc", -1}, {"data/one.arc", -1}, {"data/empty/one.arc", -1}, {"opening.bnr/", -1}, {"opening.bnr/x", -1}, {"opening", -1}, {"opening.bnrs", -1}, {"data/maps/two.arc", -1}, {"no", -1},
    };
    for (const auto& p : paths) {
        const int32_t found = find_entry(all, p.path);
        if (found != p.entry) std::printf("  \"%s\"\n", p.path);
        CHECK_EQ(found, p.entry);
    }
    CHECK_EQ(find_entry({}, "x"), -1);
}

TEST_CASE(damaged) {
    const Bytes good = table(0);
    CHECK(parses(good));
    const struct { const char* what; size_t at; uint32_t value; } all[] = {
        {"the root is a file", 0, 0}, {"no entries", 8, 0}, {"more entries than bytes", 8, 0x1000}, {"a count that wraps", 8, 0xFFFFFFFF}, {"a name outside", 12, 0x00FFFFFF},
        {"a directory in another", 2 * 12 + 4, 1}, {"a directory that ends before itself", 2 * 12 + 8, 2}, {"a directory behind the end", 2 * 12 + 8, 10},
        {"a directory longer than the one around it", 4 * 12 + 8, 8}, {"a directory shorter than what says to be in it", 2 * 12 + 8, 3}, {"a name that is empty", 12, 0x0000000B},
    };
    for (const auto& d : all) {
        Bytes bad = good;
        put32(bad, d.at, d.value);
        std::string error;
        const bool taken = parses(bad, &error);
        if (taken) std::printf("  taken: %s\n", d.what);
        CHECK(!taken && error.starts_with("fst.bin: "));
    }
    Bytes slash = good;
    slash[9 * 12] = '/';
    CHECK(!parses(slash));
    for (size_t n = 0; n < 9 * 12 + 1; ++n) CHECK(!parses(Bytes(good.begin(), good.begin() + std::ptrdiff_t(n))));
    // The last name has lost its end.
    Bytes open(good.begin(), good.begin() + 9 * 12 + 50);
    CHECK(!parses(open));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(read_and_written);
RUN(searched);
RUN(damaged);
TEST_MAIN_END
