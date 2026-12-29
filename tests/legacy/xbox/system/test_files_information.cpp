// What a file says of itself, and what a title changes on it: dates, attributes, its name, its end, and whether it is there at all.
#include "test_files.hpp"

using namespace files_test;

constexpr int64_t kSecond = 10'000'000;                                             // of a console's date

// ---------------------------------------------------------------------------------------------------- asking
static uint32_t asked(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const uint32_t file = t.create("E:\\Dir", kToRead, kCreate, kDirectoryFile | kSync), one = t.create("E:\\Dir\\One.bin", kToBoth, kCreate, kSync, kShareRead, kArchive);
    CHECK_EQ(t.write(one, std::string(100, 'x')), kStatusSuccess);

    const BasicInformation b = t.query<BasicInformation>(one, kFileBasic);
    CHECK_EQ(t.information, 40u);
    CHECK_EQ(b.FileAttributes, uint32_t(kArchive));
    CHECK(b.CreationTime > 0 && b.CreationTime % (2 * kSecond) == 0 && b.LastWriteTime >= b.CreationTime && b.ChangeTime == b.LastWriteTime);
    const StandardInformation s = t.query<StandardInformation>(one, kFileStandard);
    CHECK(s.EndOfFile == 100 && s.AllocationSize == 16384 && s.NumberOfLinks == 1 && !s.DeletePending && !s.Directory);
    const NetworkOpenInformation n = t.query<NetworkOpenInformation>(one, kFileNetworkOpen);
    CHECK(n.EndOfFile == 100 && n.AllocationSize == 16384 && n.FileAttributes == kArchive && n.CreationTime == b.CreationTime);
    CHECK(t.query<int64_t>(one, kFileInternal) != t.query<int64_t>(file, kFileInternal));
    CHECK_EQ(t.query<uint32_t>(one, kFileEa), 0u);
    CHECK_EQ(t.query<uint32_t>(one, kFileAlignment), 0u);
    CHECK_EQ(t.query<uint32_t>(one, kFileMode), uint32_t(kSynchronousNonalert));
    CHECK_EQ(t.query<int64_t>(one, kFileAttributeTag), int64_t(kArchive));          // and no reparse point
    const StandardInformation d = t.query<StandardInformation>(file, kFileStandard);
    CHECK(d.EndOfFile == 0 && d.Directory == 1);
    CHECK_EQ(t.query<BasicInformation>(file, kFileBasic).FileAttributes, uint32_t(kDirectory));
    t.close(t.create("E:\\plain", kToWrite, kCreate));
    CHECK_EQ(t.query<BasicInformation>(t.open("E:\\plain"), kFileBasic).FileAttributes, uint32_t(kNormal));

    // The name, whole and cut off, and all of it in one record.
    CHECK_EQ(t.call("NtQueryInformationFile", {one, t.block, t.buffer, 64, kFileName}), kStatusSuccess);
    CHECK(c().word(t.buffer) == 12 && std::string_view(k().ptr<char>(t.buffer + 4), 12) == "\\Dir\\One.bin" && t.information == 16);
    CHECK_EQ(t.call("NtQueryInformationFile", {one, t.block, t.buffer, 8, kFileName}), kStatusBufferOverflow);
    CHECK(c().word(t.buffer) == 12 && std::string_view(k().ptr<char>(t.buffer + 4), 4) == "\\Dir");
    CHECK_EQ(t.call("NtQueryInformationFile", {one, t.block, t.buffer, 200, kFileAll}), kStatusSuccess);
    const AllInformation& all = *k().ptr<AllInformation>(t.buffer);
    CHECK(all.Basic.FileAttributes == kArchive && all.Standard.EndOfFile == 100 && all.Position == 100 && all.Mode == kSynchronousNonalert && all.Name.Length == 12);
    CHECK_EQ(all.AccessFlags & (kReadData | kWriteData | kDelete), kReadData | kWriteData);

    // Classes that nobody asks for, and buffers that are too short: known before the handle is looked at.
    for (const uint32_t what : {0u, 1u, 8u, 10u, 13u, 15u, 19u, 20u, 23u, 30u, 36u, 37u, 99u}) CHECK_EQ(t.call("NtQueryInformationFile", {0x7770, t.block, t.buffer, 256, what}), kStatusInvalidInfoClass);
    struct { uint32_t what, bytes; } const shortest[] = {{4, 40}, {5, 24}, {6, 8}, {7, 4}, {9, 8}, {14, 8}, {16, 4}, {17, 4}, {18, 104}, {21, 8}, {22, 24}, {34, 56}, {35, 8}};
    for (const auto& c : shortest) {
        CHECK_EQ(t.call("NtQueryInformationFile", {0x7770, t.block, t.buffer, c.bytes - 1, c.what}), kStatusInfoLengthMismatch);
        CHECK_EQ(t.call("NtQueryInformationFile", {0x7770, t.block, t.buffer, c.bytes, c.what}), kStatusInvalidHandle);
    }
    CHECK_EQ(t.call("NtQueryInformationFile", {one, t.block, t.buffer, 64, kFileAlternateName}), kStatusObjectNameNotFound);
    CHECK_EQ(t.call("NtQueryInformationFile", {one, t.block, t.buffer, 64, kFileStream}), kStatusInvalidParameter);

    // By name, without a handle
    CHECK_EQ(t.call("NtQueryFullAttributesFile", {t.attributes("E:\\dir\\ONE.BIN"), t.buffer}), kStatusSuccess);
    CHECK(k().ptr<NetworkOpenInformation>(t.buffer)->EndOfFile == 100 && k().ptr<NetworkOpenInformation>(t.buffer)->FileAttributes == kArchive);
    CHECK_EQ(t.call("NtQueryFullAttributesFile", {t.attributes("E:\\Dir"), t.buffer}), kStatusSuccess);
    CHECK_EQ(k().ptr<NetworkOpenInformation>(t.buffer)->FileAttributes, uint32_t(kDirectory));
    CHECK_EQ(t.call("NtQueryFullAttributesFile", {t.attributes("E:\\Dir\\Two.bin"), t.buffer}), kStatusObjectNameNotFound);
    CHECK_EQ(t.call("NtQueryFullAttributesFile", {t.attributes("E:\\Dix\\Two.bin"), t.buffer}), kStatusObjectPathNotFound);
    CHECK_EQ(t.call("NtQueryFullAttributesFile", {t.attributes("D:\\default.xbe"), t.buffer}), kStatusSuccess);

    // By pointer, as a driver does.
    CHECK_EQ(t.call("ObReferenceObjectByHandle", {one, c().variable("IoFileObjectType"), t.out}), kStatusSuccess);
    const uint32_t body = c().word(t.out);
    CHECK_EQ(NtStatus(c().call(ctx, "IoQueryFileInformation", {body, kFileStandard, 24, t.buffer, t.out})), kStatusSuccess);
    CHECK(c().word(t.out) == 24 && k().ptr<StandardInformation>(t.buffer)->EndOfFile == 100);
    CHECK_EQ(NtStatus(c().call(ctx, "IoQueryFileInformation", {body, kFileStandard, 23, t.buffer, t.out})), kStatusInfoLengthMismatch);
    c().call(ctx, "ObfDereferenceObject", {body});
    return 0;
}
TEST_CASE(asking) { CHECK_EQ(with_drives<&asked>(), 0); }

// ---------------------------------------------------------------------------------------------------- dates and attributes
static uint32_t dated(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    t.put("E:\\d.bin", "dated");
    const int64_t first = 126'000'000'000'000'000, later = first + 3 * kSecond;     // of the year 2000
    uint32_t file = t.open("E:\\d.bin", kToWrite);
    const BasicInformation before = t.query<BasicInformation>(file, kFileBasic);
    CHECK_EQ(t.set(file, kFileBasic, BasicInformation{first, 0, later, 0, kHidden | kReadOnly, 0}), kStatusSuccess);
    BasicInformation b = t.query<BasicInformation>(file, kFileBasic);
    CHECK(b.CreationTime == first && b.LastWriteTime == first + 2 * kSecond && b.LastAccessTime == before.LastAccessTime);         // every second second; 0 leaves it
    CHECK_EQ(b.FileAttributes, kHidden | kReadOnly);
    CHECK_EQ(t.set(file, kFileBasic, BasicInformation{0, 0, 0, 0, 0, 0}), kStatusSuccess);
    CHECK_EQ(t.query<BasicInformation>(file, kFileBasic).FileAttributes, kHidden | kReadOnly);
    CHECK_EQ(t.set(file, kFileBasic, BasicInformation{0, 0, 0, 0, kDirectory, 0}), kStatusInvalidParameter);
    t.close(file);
    // They are kept, although the host has no place for them.
    file = t.open("E:\\D.BIN");
    b = t.query<BasicInformation>(file, kFileBasic);
    CHECK(b.CreationTime == first && b.LastWriteTime == first + 2 * kSecond && b.FileAttributes == (kHidden | kReadOnly));
    CHECK_EQ(t.set(file, kFileBasic, BasicInformation{0, 0, 0, 0, kNormal, 0}), kStatusSuccess);
    CHECK_EQ(t.query<BasicInformation>(file, kFileBasic).FileAttributes, uint32_t(kNormal));
    t.close(file);
    CHECK_EQ(t.set(t.open("D:\\default.xbe"), kFileBasic, BasicInformation{first, 0, 0, 0, 0, 0}), kStatusInvalidDeviceRequest);
    return 0;
}
// Another run of the console, over the same folder.
static uint32_t dated_again(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    CHECK_EQ(t.query<BasicInformation>(t.open("E:\\d.bin"), kFileBasic).CreationTime, 126'000'000'000'000'000);
    CHECK(t.contents("E:\\d.bin") == "dated");
    return 0;
}
// And one after something else has written the file: what the title said was about the one before.
static uint32_t dated_by_the_host(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    CHECK(t.query<BasicInformation>(t.open("E:\\d.bin"), kFileBasic).CreationTime > 126'000'000'000'000'000 + 3600 * kSecond);
    return 0;
}
TEST_CASE(dates) {
    xbox_test::Engine engine;
    engine.folder.write("data/default.xbe", {1});
    { Running console(on_disk()); CHECK_EQ(console.run<&dated>(), 0); }
    { Running console(on_disk()); CHECK_EQ(console.run<&dated_again>(), 0); }
    char native[1024];
    size_t size = 0;
    CHECK_EQ(nue_vfs_resolve("user:xbox/Partition1/d.bin", NUE_TRUE, native, sizeof(native), &size), NUE_OK);
    const std::filesystem::path file(reinterpret_cast<const char8_t*>(native));
    std::filesystem::last_write_time(file, std::filesystem::last_write_time(file) - std::chrono::minutes(1));
    { Running console(on_disk()); CHECK_EQ(console.run<&dated_by_the_host>(), 0); }
}

// ---------------------------------------------------------------------------------------------------- size, position, deleting
static uint32_t changed(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    uint32_t file = t.create("E:\\c.bin", kToBoth | kDelete, kCreate);
    CHECK_EQ(t.write(file, "0123456789"), kStatusSuccess);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(4)), kStatusSuccess);
    CHECK_EQ(t.query<StandardInformation>(file, kFileStandard).EndOfFile, 4);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(8)), kStatusSuccess);
    CHECK_EQ(t.read(file, 16, 0), kStatusSuccess);
    CHECK(t.text(8) == std::string("0123\0\0\0\0", 8) && t.information == 8);
    CHECK_EQ(t.set(file, kFileAllocation, int64_t(100'000)), kStatusSuccess);       // room, not a length
    CHECK_EQ(t.query<StandardInformation>(file, kFileStandard).EndOfFile, 8);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(-1)), kStatusInvalidParameter);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(1) << 32), kStatusDiskFull);
    CHECK_EQ(t.set(file, kFileMode, uint32_t(kSequentialOnly)), kStatusSuccess);
    CHECK_EQ(t.query<uint32_t>(file, kFileMode), kSequentialOnly | kSynchronousNonalert);
    CHECK_EQ(t.set(file, kFileMode, uint32_t(kDeleteOnClose)), kStatusInvalidParameter);
    // Classes and lengths
    for (const uint32_t what : {0u, 1u, 5u, 9u, 15u, 18u, 34u, 37u, 99u}) CHECK_EQ(t.call("NtSetInformationFile", {0x7770, t.block, t.buffer, 256, what}), kStatusInvalidInfoClass);
    struct { uint32_t what, bytes; } const shortest[] = {{4, 40}, {10, 16}, {11, 16}, {13, 1}, {14, 8}, {16, 4}, {19, 8}, {20, 8}, {30, 8}};
    for (const auto& c : shortest) {
        CHECK_EQ(t.call("NtSetInformationFile", {0x7770, t.block, t.buffer, c.bytes - 1, c.what}), kStatusInfoLengthMismatch);
        CHECK_EQ(t.call("NtSetInformationFile", {0x7770, t.block, t.buffer, c.bytes, c.what}), kStatusInvalidHandle);
    }
    CHECK_EQ(t.set(file, kFileLink, RenameInformation{}), kStatusInvalidParameter);
    // Without the access that it takes
    const uint32_t reader = t.open("E:\\c.bin");
    CHECK_EQ(t.set(reader, kFileEndOfFile, int64_t(0)), kStatusAccessDenied);
    CHECK_EQ(t.set(reader, kFileDisposition, uint8_t(1)), kStatusAccessDenied);
    t.close(reader);

    // DeleteFile of the SDK: marked now, gone with the last handle. And back again.
    CHECK_EQ(t.set(file, kFileDisposition, uint8_t(1)), kStatusSuccess);
    CHECK_EQ(t.query<StandardInformation>(file, kFileStandard).DeletePending, 1);
    CHECK(!t.open("E:\\c.bin") && t.status == kStatusDeletePending);
    CHECK_EQ(t.set(file, kFileDisposition, uint8_t(0)), kStatusSuccess);
    t.close(file);
    file = t.open("E:\\c.bin", kToDelete);
    CHECK_EQ(t.set(file, kFileDisposition, uint8_t(1)), kStatusSuccess);
    t.close(file);
    CHECK(!t.open("E:\\c.bin") && t.status == kStatusObjectNameNotFound);
    // What is not deleted: a read-only file, a directory with something in it, the root.
    t.close(t.create("E:\\r.bin", kToWrite, kCreate, kSync, 0, kReadOnly));
    CHECK_EQ(t.set(t.open("E:\\r.bin", kToDelete), kFileDisposition, uint8_t(1)), kStatusCannotDelete);
    t.close(t.create("E:\\Dir", kToRead, kCreate, kDirectoryFile | kSync));
    t.put("E:\\Dir\\x", "x");
    const uint32_t dir = t.open("E:\\Dir", kToDelete, kDirectoryFile | kSync);
    CHECK_EQ(t.set(dir, kFileDisposition, uint8_t(1)), kStatusDirectoryNotEmpty);
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\Dir\\x")}), kStatusSuccess);
    CHECK_EQ(t.set(dir, kFileDisposition, uint8_t(1)), kStatusSuccess);
    t.close(dir);
    CHECK(!t.open("E:\\Dir") && t.status == kStatusObjectNameNotFound);
    CHECK_EQ(t.set(t.open("E:\\", kToDelete, kDirectoryFile | kSync), kFileDisposition, uint8_t(1)), kStatusCannotDelete);
    return 0;
}
TEST_CASE(changing) { CHECK_EQ(with_drives<&changed>(), 0); }

// ---------------------------------------------------------------------------------------------------- another name
static uint32_t renamed(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    t.letter("Z:", "\\Device\\Harddisk0\\Partition5");
    const auto rename = [&](uint32_t file, std::string_view to, uint32_t root = kDos, bool replace = false) {
        const AnsiString name = *k().ptr<AnsiString>(c().ansi(to));
        return t.set(file, kFileRename, RenameInformation{uint8_t(replace), {}, root, name});
    };
    t.put("E:\\a", "1");
    t.put("E:\\b", "2");
    uint32_t file = t.open("E:\\a", kToRead | kDelete);
    CHECK_EQ(t.read(file, 1), kStatusSuccess);                                      // the host's file is open
    CHECK_EQ(rename(file, "E:\\b"), kStatusObjectNameCollision);
    CHECK_EQ(rename(file, "E:\\no\\b"), kStatusObjectPathNotFound);
    CHECK_EQ(rename(file, "E:\\b*"), kStatusObjectNameInvalid);
    CHECK_EQ(rename(file, "Z:\\b"), kStatusNotSameDevice);
    const uint32_t other = t.open("E:\\b");
    CHECK_EQ(rename(file, "E:\\b", kDos, true), kStatusAccessDenied);               // somebody has it
    t.close(other);
    CHECK_EQ(rename(file, "E:\\b", kDos, true), kStatusSuccess);
    CHECK_EQ(t.read(file, 1, 0), kStatusSuccess);                                   // the handle goes on
    CHECK(t.text(1) == "1");
    CHECK_EQ(rename(file, "B"), kStatusObjectNameNotFound);                         // `\??\B`: no drive has that name
    CHECK_EQ(rename(file, "Third", 0), kStatusSuccess);                             // a name alone: in the same directory
    CHECK_EQ(t.call("NtQueryInformationFile", {file, t.block, t.buffer, 64, kFileName}), kStatusSuccess);
    CHECK(std::string_view(k().ptr<char>(t.buffer + 4), 6) == "\\Third");
    CHECK_EQ(rename(file, "E:\\THIRD"), kStatusSuccess);                            // only the case
    t.close(file);
    CHECK(!t.open("E:\\a") && t.contents("E:\\third") == "1");
    CHECK(!t.open("E:\\b") && t.status == kStatusObjectNameNotFound);
    CHECK_EQ(rename(t.open("E:\\third"), "E:\\x"), kStatusAccessDenied);            // it takes the right to delete

    // A directory takes along what is in it, and what the title said about it.
    t.close(t.create("E:\\Old", kToRead, kCreate, kDirectoryFile | kSync));
    file = t.create("E:\\Old\\f", kToWrite, kCreate, kSync, 0, kHidden);
    uint32_t dir = t.open("E:\\Old", kToDelete, kDirectoryFile | kSync);
    CHECK_EQ(rename(dir, "E:\\New"), kStatusAccessDenied);                          // a file in it is open
    t.close(file);
    CHECK_EQ(rename(dir, "E:\\Old\\Deeper"), kStatusInvalidParameter);
    CHECK_EQ(rename(dir, "E:\\New"), kStatusSuccess);
    t.close(dir);
    file = t.open("E:\\New\\f");
    CHECK_EQ(t.query<BasicInformation>(file, kFileBasic).FileAttributes, uint32_t(kHidden));
    CHECK(!t.open("E:\\Old") && t.status == kStatusObjectNameNotFound);
    return 0;
}
TEST_CASE(renaming) { CHECK_EQ(with_drives<&renamed>(), 0); }

TEST_MAIN_BEGIN
    RUN(asking);
    RUN(dates);
    RUN(changing);
    RUN(renaming);
TEST_MAIN_END
