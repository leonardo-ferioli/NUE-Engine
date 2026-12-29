// A folder with the files of a disc: it gets a file system and sectors, and reads the files when they are asked for.
#include "disc_images.hpp"

using namespace disc_test;

namespace {

void write_all(const Folder& folder, const std::string& in, const Contents& contents) {
    for (auto file = contents.files.rbegin(); file != contents.files.rend(); ++file) folder.write(in + file->first, file->second);      // in another order than that of their names
}
uint32_t sector_of_file(const disc::FileSystem& files, const char* path) { disc::File f; CHECK(files.find(path, &f)); return f.sector; }

}  // namespace

TEST_CASE(the_files_of_a_disc) {
    const Folder folder("folder1");
    write_all(folder, "My disc-1/", Contents());
    folder.write("My disc-1/.hidden", Bytes(5, 1));
    std::filesystem::create_directories(std::filesystem::path(folder.name("My disc-1")) / "NOTHING");
    const auto d = open_disc(folder.name("My disc-1"));
    if (!d) return;
    check_files(*d, {}, "MY_DISC_1");
    disc::FileSystem files;
    CHECK(files.mount(*d, nullptr));
    CHECK(!files.find(".hidden", nullptr));
    disc::File f;
    CHECK(files.find("NOTHING", &f) && f.folder);
    CHECK(files.find("Z.BIN", &f));
    CHECK(f.date[0] > 120 && f.date[1] >= 1 && f.date[1] <= 12 && f.date[2] >= 1 && f.date[2] <= 31 && f.date[3] < 24 && f.date[4] < 60 && f.date[5] < 60);
    // In the order of their paths, one behind the other.
    const uint32_t a = sector_of_file(files, "DATA/A.BIN");
    CHECK_EQ(sector_of_file(files, "DATA/SUB/B.BIN"), a + 3);
    CHECK_EQ(sector_of_file(files, "SYSTEM.CNF"), a + 5);
    CHECK_EQ(sector_of_file(files, "Z.BIN"), a + 6);
    CHECK_EQ(d->sectors(), a + 8);
    CHECK(data_of(*d, d->sectors()).empty());
    CHECK(part(data_of(*d, a + 7), 1, 2047) == Bytes(2047, 0));    // behind the end of the last file
}

TEST_CASE(the_same_folder_is_the_same_disc) {
    const Folder folder("folder2");
    write_all(folder, "a/", Contents());
    const auto one = open_disc(folder.name("a")), two = open_disc(folder.name("a") + "/");
    if (!one || !two) return;
    CHECK_EQ(one->sectors(), two->sectors());
    bool all = true;
    for (uint32_t i = 0; i < one->sectors(); ++i) all = all && !data_of(*one, i).empty() && data_of(*one, i) == data_of(*two, i);
    CHECK(all);
}

TEST_CASE(more_files_than_stay_open) {
    const Folder folder("folder3");
    Contents contents;
    contents.files.clear();
    for (int i = 0; i < 20; ++i) contents.files.push_back({"F" + std::to_string(100 + i) + ".BIN", noise(size_t(i) * 500 + 1, uint32_t(i))});
    write_all(folder, "a/", contents);
    for (const uint32_t open_files : {0u, 1u, 3u, 8u}) {
        disc::OpenOptions options;
        options.open_files = open_files;
        std::string error;
        const auto d = disc::open(folder.name("a"), &error, options);
        CHECK(d != nullptr);
        if (d) check_files(*d, contents, "A");
    }
}

TEST_CASE(a_file_that_changes) {
    const Folder folder("folder4");
    write_all(folder, "a/", Contents());
    const auto d = open_disc(folder.name("a"));
    if (!d) return;
    disc::FileSystem files;
    CHECK(files.mount(*d, nullptr));
    folder.write("a/Z.BIN", Bytes(3, 1));                          // shorter than it was when the disc was made
    std::filesystem::remove(std::filesystem::path(folder.name("a")) / "SYSTEM.CNF");
    Bytes out;
    CHECK(!files.read_all("Z.BIN", &out) && out.empty());
    CHECK(!files.read_all("SYSTEM.CNF", &out));
    CHECK(files.read_all("DATA/A.BIN", &out) && out == noise(5000, 1));
}

TEST_CASE(a_folder_without_files) {
    const Folder folder("folder5");
    check_refused(folder.name(""), "no files");
    std::filesystem::create_directories(std::filesystem::path(folder.name("")) / "a" / "b");
    check_refused(folder.name("a"), "no files");
}

TEST_MAIN_BEGIN
    RUN(the_files_of_a_disc);
    RUN(the_same_folder_is_the_same_disc);
    RUN(more_files_than_stay_open);
    RUN(a_file_that_changes);
    RUN(a_folder_without_files);
TEST_MAIN_END
