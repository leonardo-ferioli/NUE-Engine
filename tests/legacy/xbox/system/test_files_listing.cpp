// Directories as XAPI's FindFirstFile and FindNextFile read them: one entry for each call, the mask of the first one for all, and FATX's names.
#include "test_files.hpp"

using namespace files_test;

static uint32_t find(Title& t, uint32_t directory, const char* mask, bool restart, uint32_t bytes = 512, uint32_t what = kFileDirectory) {
    return uint32_t(t.call("NtQueryDirectoryFile", {directory, 0, 0, 0, t.block, t.buffer, bytes, what, mask ? c().ansi(mask) : 0, restart ? 1u : 0u}));
}
static std::string found(Title& t) {
    const DirectoryInformation& d = *k().ptr<DirectoryInformation>(t.buffer);
    CHECK_EQ(t.information, 64 + d.FileNameLength);
    return {k().ptr<char>(t.buffer + 64), d.FileNameLength};
}
// All of it, as the SDK's loop does
static std::string all(Title& t, uint32_t directory, const char* mask) {
    std::string names;
    for (uint32_t status = find(t, directory, mask, true); status == 0; status = find(t, directory, nullptr, false)) names += found(t) + ' ';
    return names;
}

static uint32_t listed(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    uint32_t root = t.open("E:\\", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(find(t, root, "*", true), uint32_t(kStatusNoSuchFile));                // nothing, not even "." and ".."
    CHECK_EQ(find(t, root, nullptr, false), uint32_t(kStatusNoMoreFiles));
    t.put("E:\\b.sav", "four");
    t.put("E:\\A.sav", std::string(20'000, 'a'));
    t.put("E:\\notes", "");
    t.close(t.create("E:\\Dir", kToRead, kCreate, kDirectoryFile | kSync));
    t.put("E:\\Dir\\inside", "");

    CHECK(all(t, root, "*") == "A.sav b.sav Dir notes ");
    CHECK(all(t, root, "*.*") == "A.sav b.sav Dir notes ");                         // also what has no '.'
    CHECK(all(t, root, nullptr) == "A.sav b.sav Dir notes ");
    CHECK(all(t, root, "*.SAV") == "A.sav b.sav ");
    CHECK(all(t, root, "?.sav") == "A.sav b.sav ");
    CHECK(all(t, root, "D*r") == "Dir ");
    CHECK(all(t, root, "b.sav") == "b.sav ");
    CHECK_EQ(find(t, root, "c*", true), uint32_t(kStatusNoSuchFile));

    // The record of an entry, and what a restart does.
    CHECK_EQ(find(t, root, "*.sav", true), 0u);
    const DirectoryInformation a = *k().ptr<DirectoryInformation>(t.buffer);
    CHECK(a.NextEntryOffset == 0 && a.EndOfFile == 20'000 && a.AllocationSize == 32'768 && a.FileAttributes == kNormal && a.FileNameLength == 5 && a.LastWriteTime > 0);
    CHECK_EQ(find(t, root, "Dir", true), 0u);
    CHECK(k().ptr<DirectoryInformation>(t.buffer)->FileAttributes == kDirectory && k().ptr<DirectoryInformation>(t.buffer)->EndOfFile == 0);
    CHECK_EQ(find(t, root, nullptr, true), 0u);                                     // from the beginning, with the mask of before
    CHECK(found(t) == "Dir");
    t.close(root);

    // A handle that begins without a restart: its first call has the mask.
    root = t.open("E:\\", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(find(t, root, "*.sav", false), 0u);
    CHECK(found(t) == "A.sav");
    CHECK_EQ(find(t, root, "Dir", false), 0u);                                      // a later one does not
    CHECK(found(t) == "b.sav");
    CHECK_EQ(find(t, root, nullptr, false), uint32_t(kStatusNoMoreFiles));

    // Names alone, buffers that are too short, and what is no directory.
    CHECK_EQ(find(t, root, "notes", true, 512, kFileNames), 0u);
    CHECK(c().word(t.buffer + 8) == 5 && std::string_view(k().ptr<char>(t.buffer + 12), 5) == "notes");
    CHECK_EQ(find(t, root, "notes", true, 64 + 4), uint32_t(kStatusBufferOverflow));
    CHECK(std::string_view(k().ptr<char>(t.buffer + 64), 4) == "note" && k().ptr<DirectoryInformation>(t.buffer)->FileNameLength == 5);
    CHECK_EQ(find(t, root, "*", true, 63), uint32_t(kStatusInfoLengthMismatch));
    CHECK_EQ(find(t, root, "*", true, 512, 9), uint32_t(kStatusInvalidInfoClass));
    CHECK_EQ(find(t, t.open("E:\\b.sav"), "*", true), uint32_t(kStatusInvalidParameter));

    // What is being written now, which the host may not know yet, with the attributes that the title gave it.
    const uint32_t open = t.create("E:\\Dir\\new", kToWrite, kCreate, kSync, 0, kHidden);
    CHECK_EQ(t.write(open, "123"), kStatusSuccess);
    const uint32_t dir = t.open("E:\\Dir", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(find(t, dir, "new", true), 0u);
    CHECK(k().ptr<DirectoryInformation>(t.buffer)->EndOfFile == 3 && k().ptr<DirectoryInformation>(t.buffer)->FileAttributes == kHidden);
    t.close(open);
    CHECK_EQ(find(t, dir, "new", true), 0u);
    CHECK(k().ptr<DirectoryInformation>(t.buffer)->EndOfFile == 3 && k().ptr<DirectoryInformation>(t.buffer)->FileAttributes == kHidden);
    return 0;
}
TEST_CASE(find_files) { CHECK_EQ(with_drives<&listed>(), 0); }

// Files that something else put there: the disc's, and one on the hard disk that the console could not have.
static uint32_t of_the_host(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    uint32_t root = t.open("D:\\", kToRead, kDirectoryFile | kSync);
    CHECK(all(t, root, "*") == "default.xbe Media ");
    CHECK_EQ(find(t, root, "default.xbe", true), 0u);
    CHECK_EQ(k().ptr<DirectoryInformation>(t.buffer)->FileAttributes, uint32_t(kReadOnly));
    root = t.open("D:\\MEDIA", kToRead, kDirectoryFile | kSync);
    CHECK(all(t, root, "*") == "Level1.bin ");
    CHECK_EQ(nue_file_save(("user:xbox/Partition1/" + std::string(50, 'l')).c_str(), "1", 1), NUE_OK);
    CHECK_EQ(nue_file_save("user:xbox/Partition1/fine", "1", 1), NUE_OK);
    t.put("E:\\aux", "x");
    root = t.open("E:\\", kToRead, kDirectoryFile | kSync);
    CHECK(all(t, root, "*") == "aux fine ");
    CHECK(c().said("cannot have a file with the name"));
    return 0;
}
TEST_CASE(what_is_on_the_host) { CHECK_EQ(with_drives<&of_the_host>(), 0); }

TEST_CASE(masks) {
    struct { const char* name; const char* mask; bool expected; } const cases[] = {
        {"a", "", true}, {"a", "*", true}, {"a", "*.*", true}, {"save.dat", "*.dat", true}, {"save.dat", "*.DA?", true}, {"save.dat", "s*e*t", true}, {"save.dat", "s*x*t", false},
        {"save.dat", "save", false}, {"save.dat", "save*", true}, {"save", "save.*", false}, {"aab", "*ab", true}, {"aab", "a?", false}, {"abcabd", "*abd", true}, {"", "?", false},
    };
    for (const auto& m : cases) {
        const bool is = matches(m.name, m.mask);
        if (is != m.expected) std::printf("  \"%s\" and \"%s\"\n", m.name, m.mask);
        CHECK_EQ(is, m.expected);
    }
}

TEST_MAIN_BEGIN
    RUN(find_files);
    RUN(what_is_on_the_host);
    RUN(masks);
TEST_MAIN_END
