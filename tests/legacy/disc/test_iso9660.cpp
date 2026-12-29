// The file system: names, reading, which file a sector belongs to, and discs that are damaged or that few tools write.
#include "disc_images.hpp"

using namespace disc_test;

namespace {

struct Mounted {
    explicit Mounted(Bytes image) : d(disc::from_memory(std::move(image), 2048)) {
        std::string error;
        right = files.mount(*d, &error);
        if (!right) std::printf("  mount: %s\n", error.c_str());
        CHECK(right);
    }
    Bytes all(const std::string& path) const { Bytes b; return files.read_all(path, &b) ? b : Bytes(); }
    std::string at(uint32_t sector) const { std::string path; return files.at_sector(sector, &path) ? path : "-"; }
    std::unique_ptr<disc::Disc> d;
    disc::FileSystem files;
    bool right = false;
};

constexpr uint32_t kRoot = 22, kData = 23, kSub = 24, kA = 26, kZ = 31;                          // where Contents has its folders and files

uint8_t* record(Bytes& image, uint32_t folder, const std::string& name) {
    for (uint8_t* r = image.data() + size_t(folder) * 2048; r[0]; r += r[0]) if (std::string(reinterpret_cast<const char*>(r + 33), r[32]) == name) return r;
    std::printf("  no record %s\n", name.c_str());
    std::exit(1);
}

struct Rec { std::string name; uint32_t sector, size; uint8_t flags = 0, unit = 0, gap = 0; };
// The folder in one sector, with these records after the two that every one begins with.
void put_folder(Bytes& image, uint32_t sector, uint32_t above, const std::vector<Rec>& records) {
    std::vector<Rec> all = {{std::string(1, '\0'), sector, 2048, 2}, {std::string(1, '\1'), above, 2048, 2}};
    all.insert(all.end(), records.begin(), records.end());
    uint8_t* r = image.data() + size_t(sector) * 2048;
    std::fill(r, r + 2048, uint8_t(0));
    for (const Rec& e : all) {
        r[0] = uint8_t(33 + e.name.size() + (e.name.size() % 2 == 0));
        set_both(r + 2, e.sector, 4);
        set_both(r + 10, e.size, 4);
        r[25] = e.flags;
        r[26] = e.unit;
        r[27] = e.gap;
        set_both(r + 28, 1, 2);
        r[32] = uint8_t(e.name.size());
        std::copy(e.name.begin(), e.name.end(), r + 33);
        r += r[0];
    }
}

void check_no_mount(Bytes image, const char* says) {
    disc::FileSystem files;
    const auto d = disc::from_memory(std::move(image), 2048);
    std::string error;
    CHECK(!files.mount(*d, &error));
    if (error.find(says) == std::string::npos) std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), says);
    CHECK(error.find(says) != std::string::npos);
    CHECK(!files.mount(*d, nullptr));
    disc::File file;
    CHECK(!files.find("", &file));                                 // it stays empty
}

}  // namespace

TEST_CASE(a_whole_disc) {
    const auto d = disc::from_memory(Contents().image(), 2048);
    CHECK(d != nullptr);
    CHECK_EQ(d->sectors(), 33u);
    check_files(*d);
}

TEST_CASE(lists_and_what_a_record_says) {
    const Mounted m(Contents().image());
    std::vector<disc::File> list;
    CHECK(m.files.list("", &list));
    CHECK_EQ(list.size(), size_t(3));
    if (list.size() == 3) {
        CHECK(same(list[0].name, "DATA"));
        CHECK(list[0].folder);
        CHECK_EQ(list[0].sector, kData);
        CHECK_EQ(int(list[0].xa_attributes), 0x8D55);
        CHECK(same(list[1].name, "SYSTEM.CNF"));
        CHECK(!list[1].folder);
        CHECK_EQ(list[1].size, 6u);
        CHECK_EQ(int(list[1].xa_attributes), 0x0D55);
        CHECK_EQ(int(list[1].version), 1);
        CHECK(list[1].date[0] == 100 && list[1].date[1] == 1 && list[1].date[2] == 1 && list[1].date[3] == 0);
        CHECK(same(list[2].name, "Z.BIN"));
    }
    CHECK(m.files.list("\\data/", &list) && list.size() == 3);
    CHECK(!m.files.list("Z.BIN", &list) && list.empty());
    CHECK(!m.files.list("NONE", &list));
    disc::File file;
    CHECK(m.files.find("", &file) && file.folder && file.sector == kRoot);
    CHECK(m.files.find("/", &file) && file.sector == kRoot);
    CHECK(m.files.find("DATA/SUB/../A.BIN", &file) && file.sector == kA);
    CHECK(m.files.find("../../DATA/./SUB", &file) && file.sector == kSub);
    CHECK(m.files.find("Z.BIN", nullptr));
    CHECK(!m.files.find("Z.BIN/A", &file));                        // a file is no folder
    CHECK(!m.files.find("Z.BIN;2", &file));
}

TEST_CASE(reading_pieces) {
    const Mounted m(Contents().image());
    const Bytes a = noise(5000, 1);
    disc::File file;
    CHECK(m.files.find("DATA/A.BIN", &file));
    for (const uint32_t offset : {0u, 1u, 2047u, 2048u, 2049u, 4095u, 4999u, 5000u, 6000u}) for (const uint32_t bytes : {0u, 1u, 2u, 2048u, 2050u, 4097u, 9000u}) {
        Bytes got(bytes + 1, 0xEE);
        const uint32_t count = m.files.read(file, offset, got.data(), bytes);
        const Bytes right = part(a, offset, bytes);
        CHECK_EQ(size_t(count), right.size());
        CHECK(std::equal(right.begin(), right.end(), got.begin()));
        CHECK_EQ(int(got[right.size()]), 0xEE);                    // nothing behind what was asked for
    }
}

TEST_CASE(which_file_a_sector_belongs_to) {
    const Mounted m(Contents().image());
    CHECK(same(m.at(25), "SYSTEM.CNF"));
    for (uint32_t s : {26u, 27u, 28u}) CHECK(same(m.at(s), "DATA/A.BIN"));
    for (uint32_t s : {29u, 30u}) CHECK(same(m.at(s), "DATA/SUB/B.BIN"));
    CHECK(same(m.at(kZ), "Z.BIN"));                          // and not the empty file, whose record has the same sector
    for (uint32_t s : {0u, 16u, kRoot, kSub, 33u, 1000000u}) CHECK(same(m.at(s), "-"));
    std::string path = "x";
    CHECK(!m.files.at_sector(0, &path) && path.empty());
    CHECK(m.files.at_sector(26, nullptr));
}

TEST_CASE(versions_and_dots) {
    Bytes image = Contents().image();
    record(image, kRoot, "Z.BIN;1")[33 + 6] = '2';
    {
        const Mounted m(image);
        disc::File file;
        CHECK(m.files.find("Z.BIN", &file) && file.version == 2);
        CHECK(m.files.find("Z.BIN;2", &file));
        CHECK(!m.files.find("Z.BIN;1", &file));
    }
    std::memcpy(record(image, kRoot, "Z.BIN;2") + 33, "ZBIN.;1", 7);                             // a name without an extension keeps its dot
    {
        const Mounted m(image);
        for (const char* name : {"ZBIN", "zbin.", "ZBIN;1", "ZBIN.;1"}) CHECK(m.all(name) == noise(2049, 3));
        CHECK(same(m.at(kZ), "ZBIN."));
    }
    record(image, kRoot, "ZBIN.;1")[32] = 4;                       // no dot, no version: many discs have none
    {
        const Mounted m(image);
        for (const char* name : {"ZBIN", "ZBIN;1"}) CHECK(m.all(name) == noise(2049, 3));
        CHECK(!m.files.find("ZBIN;2", nullptr));
    }
}

TEST_CASE(numbers_that_are_wrong_in_one_of_their_two_forms) {
    const Bytes good = Contents().image();
    for (const int at : {2, 6, 10, 14}) {                          // the sector and the size, the low and the high byte first
        Bytes image = good;
        std::fill_n(record(image, kRoot, "Z.BIN;1") + at, 4, uint8_t(0xFF));
        const Mounted m(image);
        CHECK(m.all("Z.BIN") == noise(2049, 3));
    }
    Bytes image = good;
    std::fill_n(image.data() + 16 * 2048 + 128, 2, uint8_t(0));    // the size of a block
    CHECK(Mounted(image).right);
}

TEST_CASE(an_extended_record_before_the_data) {
    Bytes image = Contents().image();
    uint8_t* const r = record(image, kRoot, "Z.BIN;1");
    r[1] = 2;
    set_both(r + 2, kZ - 2, 4);
    CHECK(Mounted(image).all("Z.BIN") == noise(2049, 3));
}

TEST_CASE(files_in_pieces) {
    Bytes image = Contents().image();
    put_folder(image, kData, kRoot, {{"BIG.BIN;1", kA, 2048, 0x80}, {"BIG.BIN;1", kA + 1, 2952, 0}, {"SPLIT.BIN;1", kA, 2048, 0x80}, {"SPLIT.BIN;1", kZ, 10, 0}, {"T.BIN;1", kZ, 10, 0}});
    const Mounted m(image);
    std::vector<disc::File> list;
    CHECK(m.files.list("DATA", &list));
    CHECK_EQ(list.size(), size_t(3));
    CHECK(m.all("DATA/BIG.BIN") == noise(5000, 1));                // the second piece follows the first
    CHECK(m.all("DATA/SPLIT.BIN") == part(noise(5000, 1), 0, 2048));                             // it does not: what can be read is, and the log says so
    CHECK(m.all("DATA/T.BIN") == part(noise(2049, 3), 0, 10));
}

TEST_CASE(interleaved_files) {
    Contents contents;
    contents.files = {{"ALL.BIN", noise(8 * 2048, 9)}};            // sectors 23 to 30
    Bytes image = contents.image();
    const Bytes all = noise(8 * 2048, 9);
    put_folder(image, kRoot, kRoot, {{"ONE;1", 23, 3 * 2048 + 5, 0, 1, 1}, {"TWO;1", 24, 2 * 2048, 0, 1, 1}, {"WIDE;1", 24, 3 * 2048, 0, 2, 3}});
    const Mounted m(image);
    Bytes one, two, wide;
    for (const size_t s : {0, 2, 4}) add(one, part(all, s * 2048, 2048));
    add(one, part(all, 6 * 2048, 5));
    for (const size_t s : {1, 3}) add(two, part(all, s * 2048, 2048));
    for (const size_t s : {1, 2, 6}) add(wide, part(all, s * 2048, 2048));
    CHECK(m.all("ONE") == one);
    CHECK(m.all("TWO") == two);
    CHECK(m.all("WIDE") == wide);
    disc::File file;
    uint8_t across[4];
    CHECK(m.files.find("ONE", &file) && file.unit == 1 && file.gap == 1);
    CHECK_EQ(m.files.read(file, 2046, across, 4), 4u);
    CHECK(std::equal(across, across + 4, one.begin() + 2046));
    CHECK(same(m.at(23), "ONE"));
    CHECK(same(m.at(24), "TWO"));
    CHECK(same(m.at(25), "WIDE"));                                 // of two files that say they have it, the one that begins nearest
    CHECK(same(m.at(26), "TWO"));
    CHECK(same(m.at(27), "ONE"));
    CHECK(same(m.at(28), "-"));
    CHECK(same(m.at(29), "WIDE"));
    CHECK(same(m.at(30), "-"));
}

TEST_CASE(files_that_belong_to_another) {
    Bytes image = Contents().image();
    put_folder(image, kData, kRoot, {{"A.BIN;1", kZ, 10, 4}, {"A.BIN;1", kA, 5000, 0}, {"B.BIN;1", kZ, 10, 4}});
    const Mounted m(image);
    CHECK(m.all("DATA/A.BIN") == noise(5000, 1));                  // the file itself, though the other one stands first
    CHECK(m.all("DATA/B.BIN") == part(noise(2049, 3), 0, 10));     // there is no other
}

TEST_CASE(damaged_folders) {
    Bytes image = Contents().image();
    record(image, kData, "EMPTY.BIN;1")[0] = 20;                   // no record is that short
    {
        const Mounted m(image);
        CHECK(m.all("DATA/A.BIN") == noise(5000, 1));              // it stands before the damaged one
        CHECK(!m.files.find("DATA/SUB/B.BIN", nullptr));           // it stands behind it
        CHECK(m.all("Z.BIN") == noise(2049, 3));
    }
    image = Contents().image();
    set_both(record(image, kData, "SUB") + 2, kData, 4);           // a folder that holds itself
    {
        const Mounted m(image);
        CHECK(m.all("DATA/SUB/SUB/SUB/A.BIN") == noise(5000, 1));
        CHECK(same(m.at(kA), "DATA/A.BIN"));
        CHECK(same(m.at(29), "-"));                          // nothing leads there any more
    }
    image = Contents().image();
    set_both(record(image, kRoot, "Z.BIN;1") + 10, 0xFFFFF000u, 4);                              // a size that no disc has
    {
        const Mounted m(image);
        Bytes out;
        CHECK(!m.files.read_all("Z.BIN", &out));
        CHECK_EQ(out.size(), size_t(2 * 2048));                    // to the end of the disc
        CHECK(same(m.at(32), "Z.BIN"));
    }
}

TEST_CASE(images_that_are_cut_off) {
    const Bytes image = Contents().image();
    const Mounted m(part(image, 0, (kA + 1) * 2048));
    Bytes out;
    CHECK(m.all("SYSTEM.CNF").size() == 6);
    CHECK(!m.files.read_all("DATA/A.BIN", &out));
    CHECK(out == part(noise(5000, 1), 0, 2048));                   // what is there
    CHECK(!m.files.read_all("Z.BIN", &out) && out.empty());
    CHECK(!m.files.read_all("DATA", &out) && !m.files.read_all("NONE", &out));
    check_no_mount(part(image, 0, kRoot * 2048), "root folder");
    check_no_mount(part(image, 0, 16 * 2048), "sector 16");
}

TEST_CASE(no_file_system) {
    const Bytes good = Contents().image();
    check_no_mount(Bytes(40 * 2048, 0), "sector 16");
    Bytes image = good;
    image[16 * 2048] = 2;                                          // a supplementary descriptor, and then the end of the list
    check_no_mount(image, "primary");
    image = good;
    set_both(image.data() + 16 * 2048 + 128, 512, 2);
    check_no_mount(image, "blocks of 512");
    image = good;
    image[16 * 2048 + 156 + 25] = 0;                               // the root is not a folder
    check_no_mount(image, "root folder");
    const disc::FileSystem none{};
    disc::File file;
    std::vector<disc::File> list;
    Bytes out;
    uint8_t byte;
    CHECK(!none.find("A", &file) && !none.list("", &list) && !none.read_all("A", &out) && none.read(file, 0, &byte, 1) == 0 && !none.at_sector(20, nullptr));
}

TEST_CASE(descriptors_before_the_primary_one) {
    Bytes image = Contents().image();
    Bytes moved(image.begin(), image.end());
    std::copy_n(image.begin() + 16 * 2048, 2048, moved.begin() + 17 * 2048);                     // the terminator goes; the list ends with what follows
    moved[16 * 2048] = 0;                                          // a boot record
    CHECK(Mounted(moved).all("Z.BIN") == noise(2049, 3));
}

TEST_CASE(mounting_again) {
    Mounted m(Contents().image());
    CHECK(same(m.at(kA), "DATA/A.BIN"));
    Contents other;
    other.files = {{"OTHER.BIN", noise(100, 7)}};
    const auto d = disc::from_memory(other.image(), 2048);
    CHECK(m.files.mount(*d, nullptr));
    CHECK(!m.files.find("DATA/A.BIN", nullptr));
    CHECK(same(m.at(23), "OTHER.BIN"));
}

TEST_MAIN_BEGIN
    RUN(a_whole_disc);
    RUN(lists_and_what_a_record_says);
    RUN(reading_pieces);
    RUN(which_file_a_sector_belongs_to);
    RUN(versions_and_dots);
    RUN(numbers_that_are_wrong_in_one_of_their_two_forms);
    RUN(an_extended_record_before_the_data);
    RUN(files_in_pieces);
    RUN(interleaved_files);
    RUN(files_that_belong_to_another);
    RUN(damaged_folders);
    RUN(images_that_are_cut_off);
    RUN(no_file_system);
    RUN(descriptors_before_the_primary_one);
    RUN(mounting_again);
TEST_MAIN_END
