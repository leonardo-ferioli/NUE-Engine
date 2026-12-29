// ImageBuilder: its images are taken apart here by the standard (ECMA-119), with nothing of the reader. The path tables, which the reader does not use, have to say the same as the folders.
#include "disc_images.hpp"

#include <map>

using namespace disc_test;

namespace {

struct Entry { std::string name; uint32_t sector = 0, size = 0; bool folder = false; };

// The records of a folder. Checks what a record has to be.
std::vector<Entry> records(const Bytes& image, uint32_t sector, uint32_t size, uint32_t self, uint32_t above) {
    std::vector<Entry> out;
    CHECK_EQ(size % 2048, 0u);
    std::string last;
    int number = 0;
    for (uint32_t s = 0; s < size / 2048; ++s) {
        const uint8_t* const begin = image.data() + size_t(sector + s) * 2048;
        CHECK(begin[0] != 0);                                      // no sector is empty
        for (uint32_t at = 0; at < 2048 && begin[at]; at += begin[at], ++number) {
            const uint8_t* const r = begin + at;
            CHECK(at + r[0] <= 2048);                              // it does not cross the end of the sector
            CHECK_EQ(int(r[0]) % 2, 0);
            Entry e;
            e.sector = little(r + 2, 4);
            e.size = little(r + 10, 4);
            e.folder = (r[25] & 2) != 0;
            e.name.assign(reinterpret_cast<const char*>(r + 33), r[32]);
            CHECK_EQ(big(r + 6, 4), e.sector);
            CHECK_EQ(big(r + 14, 4), e.size);
            CHECK_EQ(little(r + 28, 2), 1u);
            CHECK_EQ(big(r + 30, 2), 1u);
            const uint8_t* const xa = r + 33 + r[32] + (r[32] % 2 == 0 ? 1 : 0);
            CHECK_EQ(int(xa - r) + 14, int(r[0]));
            CHECK(xa[6] == 'X' && xa[7] == 'A');
            CHECK_EQ(big(xa + 4, 2), e.folder ? 0x8D55u : 0x0D55u);
            if (number == 0) { CHECK(e.name == std::string(1, '\0')); CHECK_EQ(e.sector, self); CHECK_EQ(e.size, size); CHECK(e.folder); continue; }
            if (number == 1) { CHECK(e.name == std::string(1, '\1')); CHECK_EQ(e.sector, above); CHECK(e.folder); continue; }
            std::string big_letters = e.name;
            for (char& c : big_letters) if (c >= 'a' && c <= 'z') c = char(c - 32);
            CHECK(last < big_letters);
            last = big_letters;
            out.push_back(e);
        }
    }
    return out;
}

// Every file with its path, found through the path table.
std::map<std::string, Entry> take_apart(const Bytes& image) {
    std::map<std::string, Entry> files;
    CHECK_EQ(image.size() % 2048, size_t(0));
    const uint8_t* const d = image.data() + 16 * 2048;
    CHECK(d[0] == 1 && std::memcmp(d + 1, "CD001\1", 6) == 0);
    CHECK(d[2048] == 255 && std::memcmp(d + 2049, "CD001\1", 6) == 0);
    CHECK_EQ(size_t(little(d + 80, 4)) * 2048, image.size());
    CHECK_EQ(big(d + 84, 4), little(d + 80, 4));
    CHECK_EQ(little(d + 128, 2), 2048u);
    CHECK_EQ(big(d + 130, 2), 2048u);
    CHECK(std::memcmp(d + 1024, "CD-XA001", 8) == 0);
    const uint32_t table_bytes = little(d + 132, 4);
    CHECK_EQ(big(d + 136, 4), table_bytes);
    const uint8_t* const low = image.data() + size_t(little(d + 140, 4)) * 2048;
    const uint8_t* const high = image.data() + size_t(big(d + 148, 4)) * 2048;
    CHECK(std::memcmp(low, image.data() + size_t(little(d + 144, 4)) * 2048, table_bytes) == 0);                    // the second copies
    CHECK(std::memcmp(high, image.data() + size_t(big(d + 152, 4)) * 2048, table_bytes) == 0);

    struct Folder { std::string path; uint32_t sector = 0, parent = 0; std::map<std::string, uint32_t> folders; };
    std::vector<Folder> folders;
    for (uint32_t at = 0; at < table_bytes;) {
        const uint8_t *const l = low + at, *const h = high + at;
        const uint32_t length = l[0];
        CHECK_EQ(int(h[0]), int(length));
        Folder f;
        f.sector = little(l + 2, 4);
        f.parent = little(l + 6, 2);
        CHECK_EQ(big(h + 2, 4), f.sector);
        CHECK_EQ(big(h + 6, 2), f.parent);
        CHECK(std::memcmp(l + 8, h + 8, length) == 0);
        const std::string name(reinterpret_cast<const char*>(l + 8), length);
        if (folders.empty()) {
            CHECK(name == std::string(1, '\0'));
            CHECK_EQ(f.parent, 1u);
            CHECK_EQ(f.sector, little(d + 158, 4));
        } else {
            CHECK(f.parent >= 1 && f.parent <= folders.size());
            const Folder& above = folders[f.parent - 1];
            f.path = above.path + name + "/";
            const auto there = above.folders.find(name);           // the folder above has a record of it, with the same sector
            CHECK(there != above.folders.end());
            if (there != above.folders.end()) CHECK_EQ(there->second, f.sector);
        }
        const uint32_t size = little(image.data() + size_t(f.sector) * 2048 + 10, 4);
        const uint32_t above = folders.empty() ? f.sector : folders[f.parent - 1].sector;
        for (const Entry& e : records(image, f.sector, size, f.sector, above)) {
            if (e.folder) f.folders[e.name] = e.sector;
            else files[f.path + e.name] = e;
        }
        folders.push_back(f);
        at += 8 + length + length % 2;
    }
    size_t named = 1;
    for (const Folder& f : folders) named += f.folders.size();
    CHECK_EQ(folders.size(), named);                               // each folder that has a record is in the table
    return files;
}

void check_contents(const Bytes& image, const std::map<std::string, Entry>& files, const std::string& path, const Bytes& bytes) {
    const auto there = files.find(path);
    if (there == files.end()) { std::printf("  %s is missing\n", path.c_str()); CHECK(false); return; }
    CHECK_EQ(size_t(there->second.size), bytes.size());
    CHECK(part(image, size_t(there->second.sector) * 2048, bytes.size()) == bytes);
}

}  // namespace

TEST_CASE(a_small_disc) {
    const Contents contents;
    const Bytes image = contents.image();
    const auto files = take_apart(image);
    CHECK_EQ(files.size(), contents.files.size());
    for (const auto& [path, bytes] : contents.files) check_contents(image, files, path + ";1", bytes);
    CHECK(files.at("SYSTEM.CNF;1").sector < files.at("DATA/A.BIN;1").sector);                    // in the order given
    CHECK(files.at("DATA/A.BIN;1").sector < files.at("DATA/SUB/B.BIN;1").sector);
    CHECK(same(std::string(reinterpret_cast<const char*>(image.data()) + 16 * 2048 + 40, 10), "TEST_DISC "));
    CHECK(part(image, 0, 16 * 2048) == Bytes(16 * 2048, 0));
    CHECK(part(image, size_t(files.at("DATA/A.BIN;1").sector) * 2048 + 5000, 3 * 2048 - 5000) == Bytes(3 * 2048 - 5000, 0));       // the rest of the last sector
}

TEST_CASE(folders_and_tables_of_several_sectors) {
    disc::ImageBuilder builder;
    std::map<std::string, Bytes> given;
    for (int i = 299; i >= 0; --i) {
        char path[64];
        std::snprintf(path, sizeof path, "MANY/F%03d.DAT", i);
        given[path] = noise(size_t(i) * 9, uint32_t(i));
        std::snprintf(path, sizeof path, "FOLDER%03d/ONE.DAT", i);
        given[path] = noise(10, uint32_t(i) + 1000);
    }
    for (const auto& [path, bytes] : given) builder.add(path, bytes);
    const Bytes image = builder.build("MANY");
    const auto files = take_apart(image);
    CHECK_EQ(files.size(), given.size());
    for (const auto& [path, bytes] : given) check_contents(image, files, path + ";1", bytes);
}

TEST_CASE(paths_in_every_way_of_writing_them) {
    disc::ImageBuilder builder;
    builder.add("/data\\a.bin", {1});                              // names keep their letters
    builder.add("DATA/B.BIN;1", {2});                              // the same folder; not a second ;1
    builder.add("./C", {3});
    builder.add("EMPTY/", {});
    builder.add("DATA/A.BIN", {4, 4});                             // the same file again
    builder.add("DATA", {5});                                      // a folder has that name
    builder.add("C/D", {6});                                       // a file has that name
    builder.add(std::string(300, 'X'), {7});                       // no record holds this
    builder.add("", {8});
    const Bytes image = builder.build("");
    const auto files = take_apart(image);
    CHECK_EQ(files.size(), size_t(3));
    check_contents(image, files, "data/a.bin;1", {4, 4});
    check_contents(image, files, "data/B.BIN;1", {2});
    check_contents(image, files, "C;1", {3});
    disc::FileSystem read;
    std::string error;
    const auto d = disc::from_memory(image, 2048);
    CHECK(read.mount(*d, &error));
    CHECK(same(read.volume(), ""));
    std::vector<disc::File> list;
    CHECK(read.list("EMPTY", &list) && list.empty());
}

TEST_CASE(nothing_at_all) {
    const Bytes image = disc::ImageBuilder().build("NOTHING");
    CHECK(take_apart(image).empty());
    CHECK_EQ(image.size(), size_t(23 * 2048));                     // the root folder is in sector 22
}

TEST_MAIN_BEGIN
    RUN(a_small_disc);
    RUN(folders_and_tables_of_several_sectors);
    RUN(paths_in_every_way_of_writing_them);
    RUN(nothing_at_all);
TEST_MAIN_END
