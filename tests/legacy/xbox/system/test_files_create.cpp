// Opening and creating files: what each disposition does and says, who may write where, which names there are, and directories.
#include "test_files.hpp"

using namespace files_test;

#define FAILS(call, expected) do { CHECK(!(call)); CHECK_EQ(t.status, expected); } while (0)

// ---------------------------------------------------------------------------------------------------- dispositions
static uint32_t dispositions(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");

    // Nothing is there.
    FAILS(t.create("E:\\a.txt", kToRead, kOpen), kStatusObjectNameNotFound);
    CHECK_EQ(t.information, ~0u);                                                   // an error leaves the status block alone
    FAILS(t.create("E:\\a.txt", kToWrite, kOverwrite), kStatusObjectNameNotFound);
    FAILS(t.create("E:\\no\\a.txt", kToWrite, kCreate), kStatusObjectPathNotFound);
    uint32_t file = t.create("E:\\a.txt", kToWrite, kCreate);
    CHECK(file && t.information == kCreated);
    CHECK_EQ(t.write(file, "twelve bytes"), kStatusSuccess);
    CHECK_EQ(t.information, 12u);
    t.close(file);

    // It is there: each of the six, with what is in it afterwards.
    FAILS(t.create("E:\\a.txt", kToWrite, kCreate), kStatusObjectNameCollision);
    file = t.create("E:\\A.TXT", kToRead, kOpen);                                   // the case of a name is kept and does not count
    CHECK(file && t.information == kOpened);
    t.close(file);
    file = t.create("E:\\a.txt", kToBoth, kOpenIf);
    CHECK(file && t.information == kOpened && t.query<StandardInformation>(file, kFileStandard).EndOfFile == 12);
    t.close(file);
    file = t.create("E:\\a.txt", kToWrite, kOverwrite);
    CHECK(file && t.information == kOverwritten && t.query<StandardInformation>(file, kFileStandard).EndOfFile == 0);
    t.close(file);
    t.put("E:\\a.txt", "again");
    CHECK(t.contents("E:\\a.txt") == "again");
    file = t.create("E:\\a.txt", kToWrite, kOverwriteIf);
    CHECK(file && t.information == kOverwritten);
    t.close(file);
    file = t.create("E:\\a.txt", kToWrite, kSupersede);
    CHECK(file && t.information == kSuperseded);
    t.close(file);
    // And the three that make what is not there.
    file = t.create("E:\\b.txt", kToWrite, kSupersede);
    CHECK(file && t.information == kCreated);
    t.close(file);
    file = t.create("E:\\c.txt", kToWrite, kOverwriteIf);
    CHECK(file && t.information == kCreated);
    t.close(file);
    file = t.create("E:\\d.txt", kToWrite, kOpenIf);
    CHECK(file && t.information == kCreated);
    t.close(file);
    FAILS(t.create("E:\\d.txt", kToWrite, 6), kStatusInvalidParameter);

    // A read-only file: reading only, and it is not overwritten or deleted.
    file = t.create("E:\\r.txt", kToWrite, kCreate, kSync, 0, kReadOnly | kArchive);
    CHECK(file && t.write(file, "x") == kStatusSuccess);                            // whoever makes it may write
    t.close(file);
    FAILS(t.create("E:\\r.txt", kToWrite, kOpen), kStatusAccessDenied);
    FAILS(t.create("E:\\r.txt", kToRead, kOverwrite), kStatusAccessDenied);
    FAILS(t.create("E:\\r.txt", kToRead | kDelete, kOpen, kSync | kDeleteOnClose), kStatusCannotDelete);
    CHECK(t.contents("E:\\r.txt") == "x");

    FAILS(t.create("E:\\big.bin", kToWrite, kCreate, kSync, 0, 0, kDos, 1ll << 32), kStatusInvalidParameter);           // FATX ends at 4 GiB
    FAILS(t.create("E:\\a.txt", kToRead, kOpen, kSync | kOpenByFileId), kStatusNotImplemented);
    FAILS(t.create("Q:\\a.txt", kToRead, kOpen), kStatusObjectPathNotFound);        // no such letter
    FAILS(t.create("\\??", kToRead, kOpen), kStatusObjectTypeMismatch);             // a directory of names is no device
    return 0;
}
TEST_CASE(each_disposition) { CHECK_EQ(with_drives<&dispositions>(), 0); }

// ---------------------------------------------------------------------------------------------------- the disc
static uint32_t on_disc(X86Context& ctx, uint32_t) {
    Title t(ctx);
    CHECK(t.contents("D:\\media\\LEVEL1.BIN") == "0123456789abcdefghijklmnopqrstuvwxyz");
    CHECK(t.contents("\\Device\\CdRom0\\default.xbe") == "the executable");
    CHECK(t.contents("CdRom0:\\default.xbe") == "the executable");
    for (const uint32_t access : {uint32_t(kToWrite), uint32_t(kToRead | kDelete), uint32_t(kToRead | kWriteAttributes), uint32_t(kGenericAll)}) FAILS(t.open("D:\\default.xbe", access), kStatusAccessDenied);
    for (const uint32_t disposition : {kSupersede, kCreate, kOverwrite, kOverwriteIf}) FAILS(t.create("D:\\default.xbe", kToRead, disposition), kStatusAccessDenied);
    FAILS(t.create("D:\\new.bin", kToRead, kOpenIf), kStatusObjectNameNotFound);
    FAILS(t.open("D:\\nothing\\x.bin"), kStatusObjectPathNotFound);
    // Sharing does not matter where nobody writes.
    const uint32_t first = t.open("D:\\default.xbe", kToRead, kSync, 0), second = t.open("D:\\default.xbe", kToRead, kSync, 0);
    CHECK(first && second);
    CHECK_EQ(t.write(first, "no"), kStatusAccessDenied);
    const BasicInformation b = t.query<BasicInformation>(first, kFileBasic);
    CHECK_EQ(b.FileAttributes, uint32_t(kReadOnly));
    t.close(first);
    t.close(second);
    return 0;
}
TEST_CASE(the_disc) { CHECK_EQ(with_drives<&on_disc>(), 0); }

// ---------------------------------------------------------------------------------------------------- names and directories
static uint32_t directories(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    uint32_t dir = t.create("E:\\Saves", kGenericRead | kSynchronize, kCreate, kDirectoryFile | kSync);
    CHECK(dir && t.information == kCreated);
    // A name behind an open directory has no '\' in front.
    uint32_t file = t.create("one.sav", kToWrite, kCreate, kSync, 0, 0, dir);
    CHECK(file && t.write(file, "1") == kStatusSuccess);
    t.close(file);
    CHECK(t.contents("E:\\Saves\\one.sav") == "1");
    CHECK_EQ(t.read(dir, 16), kStatusInvalidDeviceRequest);
    t.close(dir);

    FAILS(t.create("E:\\Saves", kToRead, kCreate, kDirectoryFile | kSync), kStatusObjectNameCollision);
    dir = t.create("E:\\Saves\\", kToRead, kOpenIf, kDirectoryFile | kSync);
    CHECK(dir && t.information == kOpened);
    t.close(dir);
    FAILS(t.create("E:\\Saves", kToRead, kOpen, kNonDirectoryFile | kSync), kStatusFileIsADirectory);
    FAILS(t.create("E:\\Saves", kToWrite, kOverwriteIf), kStatusObjectNameCollision);
    FAILS(t.create("E:\\Saves\\one.sav", kToRead, kOpen, kDirectoryFile | kSync), kStatusNotADirectory);
    FAILS(t.create("E:\\Saves\\one.sav\\", kToRead, kOpen), kStatusNotADirectory);
    FAILS(t.create("E:\\Saves\\one.sav\\deeper", kToRead, kOpen), kStatusObjectPathNotFound);
    FAILS(t.create("E:\\Saves\\two.sav\\", kToWrite, kCreate), kStatusObjectNameInvalid);
    dir = t.open("E:\\", kToRead, kDirectoryFile | kSync);                          // the root is always there
    CHECK(dir != 0);
    t.close(dir);
    FAILS(t.create("E:\\", kToWrite, kCreate, kDirectoryFile | kSync), kStatusObjectNameCollision);

    // Names of FATX: 42 characters, some of them not.
    const std::string longest(42, 'n');
    t.put("E:\\" + longest, "long");
    CHECK(t.contents("E:\\" + longest) == "long");
    FAILS(t.create("E:\\" + longest + "n", kToWrite, kCreate), kStatusObjectNameInvalid);
    for (const char* wrong : {"E:\\a*b", "E:\\a?b", "E:\\a:b", "E:\\a<b", "E:\\a|b", "E:\\a\"b", "E:\\a/b", "E:\\.", "E:\\..", "E:\\\\a"}) FAILS(t.create(wrong, kToWrite, kCreate), kStatusObjectNameInvalid);
    std::string deep = "E:";
    for (int n = 0; n < 6; ++n) deep += "\\" + longest;                             // 258 characters
    FAILS(t.create(deep, kToRead, kOpen), kStatusObjectNameInvalid);
    // What the console may call a file and a host may not: a device of Windows, an end that Windows cuts off, a character that is not ASCII.
    for (const char* odd : {"E:\\aux", "E:\\con.txt", "E:\\dots.", "E:\\space ", "E:\\50%41", "E:\\caf\xE9"}) {
        t.put(odd, odd);
        CHECK(t.contents(odd) == odd);
    }
    return 0;
}
TEST_CASE(names_and_directories) { CHECK_EQ(with_drives<&directories>(), 0); }

// ---------------------------------------------------------------------------------------------------- IoCreateFile
static uint32_t with_options(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const auto io = [&](std::string_view name, uint32_t access, uint32_t kind, uint32_t share, uint32_t disposition, uint32_t options, uint32_t flags) {
        c().word(t.out) = 0;
        t.call("IoCreateFile", {t.out, access, t.attributes(name), t.block, 0, kind, share, disposition, options, flags});
        return c().word(t.out);
    };
    struct { uint32_t access, kind, share, disposition, options; } const wrong[] = {
        {kToWrite, 0x8000, 0, kCreate, kSync}, {kToWrite, 0, 8, kCreate, kSync}, {kToWrite, 0, 0, 6, kSync}, {kToWrite, 0, 0, kCreate, 0x1000000}, {0, 0, 0, kCreate, kSync},
        {kToWrite, 0, 0, kCreate, kSync | kDeleteOnClose}, {kToWrite, 0, 0, kCreate, kSynchronousAlert | kSynchronousNonalert}, {kToWrite, 0, 0, kOverwriteIf, kDirectoryFile | kSync},
        {kToWrite, 0, 0, kCreate, kDirectoryFile | kNoBuffering | kSync}, {kToWrite | kAppendData, 0, 0, kCreate, kNoBuffering | kSync},
    };
    for (const auto& w : wrong) FAILS(io("E:\\p.bin", w.access, w.kind, w.share, w.disposition, w.options, kCheckParameters), kStatusInvalidParameter);
    // The title's own calls are not looked at like that.
    uint32_t file = t.create("E:\\p.bin", kToWrite, kCreate, kSync, 8, 0x8000);
    CHECK(file != 0);
    t.close(file);
    // The directory in which a file is going to get a name, and whether it is free.
    file = io("E:\\p.bin", kToWrite, 0, kShareAll, kOpen, kSync, kOpenTargetDirectory);
    CHECK(file && t.information == kExists && t.query<StandardInformation>(file, kFileStandard).Directory == 1);
    t.close(file);
    file = io("E:\\q.bin", kToWrite, 0, kShareAll, kOpen, kSync, kOpenTargetDirectory);
    CHECK(file && t.information == kDoesNotExist);
    t.close(file);
    FAILS(io("E:\\no\\q.bin", kToWrite, 0, kShareAll, kOpen, kSync, kOpenTargetDirectory), kStatusObjectPathNotFound);
    return 0;
}
TEST_CASE(io_create_file) { CHECK_EQ(with_drives<&with_options>(), 0); }

// ---------------------------------------------------------------------------------------------------- the end of a file
static uint32_t gone_with_it(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    // Delete on close: there until the last handle goes, and nobody new gets in after the first.
    const uint32_t first = t.create("E:\\t.tmp", kToWrite | kDelete, kCreate, kSync | kDeleteOnClose, kShareAll), second = t.open("E:\\t.tmp");
    CHECK(first && second);
    t.close(first);
    FAILS(t.open("E:\\t.tmp"), kStatusDeletePending);
    FAILS(t.create("E:\\t.tmp", kToWrite, kCreate), kStatusDeletePending);
    t.close(second);
    FAILS(t.open("E:\\t.tmp"), kStatusObjectNameNotFound);

    t.put("E:\\x.bin", "x");
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\x.bin")}), kStatusSuccess);
    FAILS(t.open("E:\\x.bin"), kStatusObjectNameNotFound);
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\x.bin")}), kStatusObjectNameNotFound);
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("D:\\default.xbe")}), kStatusAccessDenied);
    t.close(t.create("E:\\full", kToRead, kCreate, kDirectoryFile | kSync));
    t.put("E:\\full\\y.bin", "y");
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\full")}), kStatusDirectoryNotEmpty);
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\full\\y.bin")}), kStatusSuccess);
    CHECK_EQ(t.call("NtDeleteFile", {t.attributes("E:\\full")}), kStatusSuccess);

    // Somebody may hold a pointer to a file longer than a handle.
    const uint32_t file = t.create("E:\\z.bin", kToWrite, kCreate);
    CHECK_EQ(t.call("ObReferenceObjectByHandle", {file, c().variable("IoFileObjectType"), t.out}), kStatusSuccess);
    const uint32_t body = c().word(t.out);
    t.close(file);
    CHECK(k().ptr<FileObject>(body)->Flags & kCleanedUp);
    CHECK_EQ(NtStatus(c().call(ctx, "IoQueryFileInformation", {body, kFilePosition, 8, t.buffer, 0})), kStatusFileClosed);
    CHECK(t.create("E:\\z.bin", kToBoth, kOpen, kSync, 0) != 0);                    // nobody is in the way
    c().call(ctx, "ObfDereferenceObject", {body});
    CHECK(k().objects.type(body) == ObjectType::Any);
    CHECK(k().ptr<DeviceObject>(k().state<Drives>().partition(1).device)->ReferenceCount == 1);        // the one just opened
    return 0;
}
TEST_CASE(deleted_and_closed) { CHECK_EQ(with_drives<&gone_with_it>(), 0); }

TEST_MAIN_BEGIN
    RUN(each_disposition);
    RUN(the_disc);
    RUN(names_and_directories);
    RUN(io_create_file);
    RUN(deleted_and_closed);
TEST_MAIN_END
