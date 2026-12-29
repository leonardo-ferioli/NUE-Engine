// The drives: the letters as the SDK's start code makes them, how large the volumes are, a full one, formatting, sectors and control codes.
#include "test_files.hpp"
#include "xe/xe.hpp"

using namespace files_test;

static const std::string kDisk = "\\Device\\Harddisk0\\Partition";

// ---------------------------------------------------------------------------------------------------- what a title does before its main()
static uint32_t started(X86Context& ctx, uint32_t) {
    Title t(ctx);
    CHECK(t.contents("D:\\default.xbe") == "the executable");                       // D: is there before
    // The title's own directories, one after the other, and a letter for each.
    const auto directory = [&](const std::string& path) {
        const uint32_t handle = t.create(path, kGenericRead | kSynchronize, kOpenIf, kDirectoryFile | kSync | kOpenForBackup, kShareRead | kShareWrite);
        CHECK(handle != 0);
        if (handle) t.close(handle);
        return t.information;
    };
    for (const char* data : {"TDATA", "UDATA"}) {
        const std::string path = kDisk + "1\\" + data;
        CHECK_EQ(t.call("IoCreateSymbolicLink", {c().ansi("\\??\\T:"), c().ansi(path + "\\4d530001\\")}), kStatusObjectPathNotFound);      // there is no such directory yet: a link leads somewhere
        directory(path);
        directory(path + "\\4d530001");
        t.letter(data[0] == 'T' ? "T:" : "U:", path + "\\4d530001\\");
    }
    t.letter("Z:", kDisk + "3\\");

    // How large the drives are, then the first file.
    for (const char* letter : {"T:\\", "U:\\", "Z:\\"}) {
        const uint32_t root = t.open(letter, kToRead, kDirectoryFile | kSync);
        CHECK(root != 0);
        const SizeInformation s = t.volume<SizeInformation>(root, kVolumeSize);
        CHECK(s.SectorsPerAllocationUnit == 32 && s.BytesPerSector == 512 && s.AvailableAllocationUnits > 0 && s.AvailableAllocationUnits <= s.TotalAllocationUnits);
        const uint64_t mib = uint64_t(s.TotalAllocationUnits) * 16384 >> 20;
        CHECK(letter[0] == 'Z' ? mib >= 749 && mib < 750 : mib > 4870 && mib < 4883);
        t.close(root);
    }
    t.put("T:\\settings.ini", "volume=10");
    t.put("U:\\0001", "save");
    CHECK(t.contents(kDisk + "1\\tdata\\4D530001\\SETTINGS.INI") == "volume=10");
    const std::vector<uint8_t> there = xbox_test::load("user:xbox/Partition1/UDATA/4d530001/0001");
    CHECK(std::string(there.begin(), there.end()) == "save");

    // The letters that exist, as GetLogicalDrives finds them.
    c().word(t.out) = 0;
    const uint32_t attributes = c().memory(sizeof(ObjectAttributes)), next = c().memory(4);
    *k().ptr<ObjectAttributes>(attributes) = {kDos, 0, 0x40};
    CHECK_EQ(t.call("NtOpenDirectoryObject", {t.out, attributes}), kStatusSuccess);
    const uint32_t letters = c().word(t.out);
    std::string names;
    while (call(ctx, "NtQueryDirectoryObject", {letters, t.buffer, 256, 0, next, 0}) == 0) names += std::string(k().text(t.buffer)) + ' ';
    CHECK(names == "CdRom0: D: T: U: Z: ");

    // Another letter for the same place, and none any more.
    CHECK_EQ(t.call("IoCreateSymbolicLink", {c().ansi("\\??\\Z:"), c().ansi(kDisk + "4")}), kStatusObjectNameCollision);
    CHECK_EQ(t.call("IoDeleteSymbolicLink", {c().ansi("\\??\\Z:")}), kStatusSuccess);
    CHECK(!t.open("Z:\\") && t.status == kStatusObjectNameNotFound);
    CHECK(!t.open("Z:\\x") && t.status == kStatusObjectPathNotFound);
    CHECK_EQ(t.call("IoDeleteSymbolicLink", {c().ansi("\\??\\Z:")}), kStatusObjectNameNotFound);
    t.letter("Z:", kDisk + "4");                                                    // without a '\' at its end it is the same
    t.put("Z:\\x", "x");
    CHECK(t.contents(kDisk + "4\\x") == "x");
    return 0;
}
TEST_CASE(the_start) { CHECK_EQ(with_drives<&started>(), 0); }

static uint32_t from_a_directory(X86Context& ctx, uint32_t) {
    Title t(ctx);
    CHECK(t.contents("D:\\Level1.bin").size() == 36);
    return 0;
}
TEST_CASE(home) {                                                                   // D: is where the executable is
    SystemConfig config = on_disk();
    config.executable = "Media/second.xbe";
    CHECK_EQ(with_drives<&from_a_directory>(config), 0);
    config.executable = "\\Device\\CdRom0\\Media\\second.xbe";
    CHECK_EQ(with_drives<&from_a_directory>(config), 0);
    config.executable = "second.xbe";                                               // and where the one before said it would be
    config.launch_data.assign(sizeof(xe::LaunchDataPage), 0);
    std::strcpy(reinterpret_cast<char*>(config.launch_data.data()) + offsetof(xe::LaunchDataPage, Path), "\\Device\\CdRom0\\Media;second.xbe");
    CHECK_EQ(with_drives<&from_a_directory>(config), 0);
}

// ---------------------------------------------------------------------------------------------------- volumes
static uint32_t volumes(X86Context& ctx, uint32_t) {
    Title t(ctx);
    const uint32_t disk = t.open(kDisk + "1\\", kToRead, kDirectoryFile | kSync), disc = t.open("D:\\", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(t.call("NtQueryVolumeInformationFile", {disk, t.block, t.buffer, 24, kVolume}), kStatusSuccess);
    CHECK_EQ(t.information, 17u);                                                   // up to a label that is not there
    const VolumeInformation v = *k().ptr<VolumeInformation>(t.buffer);
    CHECK(v.SerialNumber != 0 && v.LabelLength == 0);
    const DeviceInformation d = t.volume<DeviceInformation>(disk, kVolumeDevice);
    CHECK(d.DeviceType == 7 && d.Characteristics == 0);
    CHECK_EQ(t.volume<DeviceInformation>(disc, kVolumeDevice).DeviceType, 2u);
    CHECK_EQ(t.call("NtQueryVolumeInformationFile", {disk, t.block, t.buffer, 32, kVolumeAttribute}), kStatusSuccess);
    CHECK(k().ptr<AttributeInformation>(t.buffer)->MaximumNameLength == 42 && std::string_view(k().ptr<char>(t.buffer + 12), 4) == "FATX" && t.information == 16);
    const SizeInformation s = t.volume<SizeInformation>(disc, kVolumeSize);
    CHECK(s.BytesPerSector == 2048 && s.SectorsPerAllocationUnit == 1 && s.AvailableAllocationUnits == 0 && s.TotalAllocationUnits > 0);
    for (const uint32_t what : {0u, 2u, 9u, 77u}) CHECK_EQ(t.call("NtQueryVolumeInformationFile", {disk, t.block, t.buffer, 64, what}), kStatusInvalidInfoClass);
    CHECK_EQ(t.call("NtQueryVolumeInformationFile", {disk, t.block, t.buffer, 23, kVolumeSize}), kStatusInfoLengthMismatch);
    for (const uint32_t what : {6u, 7u, 8u}) CHECK_EQ(t.call("NtQueryVolumeInformationFile", {disk, t.block, t.buffer, 64, what}), kStatusInvalidParameter);
    CHECK_EQ(t.call("ObReferenceObjectByHandle", {disk, c().variable("IoFileObjectType"), t.out}), kStatusSuccess);
    CHECK_EQ(NtStatus(call(ctx, "IoQueryVolumeInformation", {c().word(t.out), kVolumeSize, 24, t.buffer, t.out})), kStatusSuccess);
    CHECK_EQ(c().word(t.out), 24u);
    return 0;
}
TEST_CASE(what_they_say) { CHECK_EQ(with_drives<&volumes>(), 0); }

static int64_t room(Title& t, uint32_t root) { return t.volume<SizeInformation>(root, kVolumeSize).AvailableAllocationUnits; }
static uint32_t full(X86Context& ctx, uint32_t) {
    Title t(ctx);
    set_partition_bytes(k(), 1, 4096 + 4096 + 4 * 16384);                           // four clusters
    t.letter("E:", kDisk + "1");
    const uint32_t root = t.open("E:\\", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(t.volume<SizeInformation>(root, kVolumeSize).TotalAllocationUnits, 4);
    CHECK_EQ(room(t, root), 3);                                                     // the root directory has one
    const uint32_t file = t.create("E:\\a", kToBoth | kDelete, kCreate);
    CHECK_EQ(room(t, root), 3);                                                     // an empty file has none
    CHECK_EQ(t.write(file, "x"), kStatusSuccess);
    CHECK_EQ(room(t, root), 2);
    CHECK_EQ(t.write(file, std::string(40'000, 'y')), kStatusSuccess);              // three clusters in all
    CHECK_EQ(room(t, root), 0);
    CHECK_EQ(t.write(file, std::string(10'000, 'z')), kStatusDiskFull);             // nothing of it is written
    CHECK_EQ(t.query<StandardInformation>(file, kFileStandard).EndOfFile, 40'001);
    CHECK_EQ(t.write(file, std::string(9000, 'z')), kStatusSuccess);                // what is left of the last one
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(100'000)), kStatusDiskFull);
    CHECK_EQ(t.set(file, kFileAllocation, int64_t(100'000)), kStatusDiskFull);
    CHECK(!t.create("E:\\dir", kToRead, kCreate, kDirectoryFile | kSync) && t.status == kStatusDiskFull);
    CHECK(!t.create("E:\\b", kToWrite, kCreate, kSync, 0, 0, kDos, 1) && t.status == kStatusDiskFull);
    const uint32_t empty = t.create("E:\\b", kToWrite, kCreate);                    // the root directory still has a place for a name
    CHECK(empty != 0);
    CHECK_EQ(t.write(empty, "x"), kStatusDiskFull);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(16'384)), kStatusSuccess);
    CHECK_EQ(room(t, root), 2);
    CHECK_EQ(t.write(empty, "x"), kStatusSuccess);
    CHECK_EQ(t.set(file, kFileDisposition, uint8_t(1)), kStatusSuccess);
    t.close(file);
    CHECK_EQ(room(t, root), 2);
    return 0;
}
TEST_CASE(a_full_disk) { CHECK_EQ(with_drives<&full>(), 0); }

// ---------------------------------------------------------------------------------------------------- without the files
// As the SDK formats a utility drive: the volume without a '\' behind it, its sizes, a superblock, an empty table and directory, and it is mounted anew.
static uint32_t formats(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("Z:", kDisk + "5");
    t.close(t.create("Z:\\old", kToRead, kCreate, kDirectoryFile | kSync));
    t.put("Z:\\old\\file", "old");
    t.put("Z:\\hidden", "old");
    const uint32_t open = t.open("Z:\\hidden");
    // While a file is open the volume is not free, unless whoever opens it lets the others in.
    const uint32_t volume = t.open(kDisk + "5", kToBoth, kSync | kNoBuffering, kShareAll);
    CHECK(volume != 0);
    CHECK_EQ(t.call("NtDeviceIoControlFile", {volume, 0, 0, 0, t.block, kDiskGetGeometry, 0, 0, t.buffer, 24}), kStatusSuccess);
    CHECK(t.information == 24 && k().ptr<Geometry>(t.buffer)->BytesPerSector == 512 && k().ptr<Geometry>(t.buffer)->MediaType == 12);
    CHECK_EQ(t.call("NtDeviceIoControlFile", {volume, 0, 0, 0, t.block, kDiskGetPartition, 0, 0, t.buffer, 32}), kStatusSuccess);
    const PartitionInformation p = *k().ptr<PartitionInformation>(t.buffer);
    CHECK(p.PartitionLength == 0x177000ll * 512 && p.StartingOffset == 0x2EE400ll * 512 && p.PartitionNumber == 5);
    CHECK_EQ(t.read(volume, 4096, 0), kStatusSuccess);
    CHECK(t.text(4) == "FATX" && c().word(t.buffer + 8) == 32);
    CHECK_EQ(t.read(volume, 100, 0), kStatusInvalidParameter);
    CHECK_EQ(t.read(volume, 512, p.PartitionLength), kStatusEndOfFile);
    const NtStatus shorter = t.call("NtDeviceIoControlFile", {volume, 0, 0, 0, t.block, kDiskGetPartition, 0, 0, t.buffer, 31});
    CHECK_EQ(shorter, kStatusBufferTooSmall);

    std::string superblock(4096, '\xFF');
    const uint32_t head[4] = {0x58544146, 0x12345678, 32, 1};
    std::memcpy(superblock.data(), head, sizeof(head));
    CHECK_EQ(t.write(volume, superblock, 0), kStatusSuccess);
    CHECK_EQ(t.write(volume, std::string(4096, '\0'), 4096), kStatusSuccess);
    CHECK_EQ(t.call("NtFsControlFile", {volume, 0, 0, 0, t.block, kDismountVolume, 0, 0, 0, 0}), kStatusSuccess);
    CHECK_EQ(t.read(volume, 512, 0), kStatusVolumeDismounted);
    CHECK_EQ(t.read(open, 3, 0), kStatusVolumeDismounted);
    t.close(volume);
    t.close(open);
    CHECK(!t.open("Z:\\hidden") && t.status == kStatusObjectNameNotFound);
    const uint32_t root = t.open("Z:\\", kToRead, kDirectoryFile | kSync);
    CHECK_EQ(t.call("NtQueryDirectoryFile", {root, 0, 0, 0, t.block, t.buffer, 512, 1, 0, 1}), kStatusNoSuchFile);
    CHECK_EQ(t.call("NtQueryVolumeInformationFile", {root, t.block, t.buffer, 24, kVolume}), kStatusSuccess);
    CHECK_EQ(k().ptr<VolumeInformation>(t.buffer)->SerialNumber, 0x12345678u);
    t.put("Z:\\new", "new");
    CHECK(t.contents("Z:\\new") == "new");

    // A dismount alone keeps the files.
    CHECK_EQ(t.call("IoDismountVolumeByName", {c().ansi(kDisk + "5")}), kStatusSuccess);
    CHECK_EQ(t.call("NtQueryDirectoryFile", {root, 0, 0, 0, t.block, t.buffer, 512, 1, 0, 1}), kStatusVolumeDismounted);
    CHECK(t.contents("Z:\\new") == "new");
    CHECK_EQ(t.call("IoDismountVolumeByName", {c().ansi(kDisk + "9")}), kStatusObjectNameNotFound);

    // Something that is no file system: nothing opens on it until there is one again.
    const uint32_t again = t.open(kDisk + "5", kToWrite, kSync, kShareAll);
    CHECK_EQ(t.write(again, std::string(512, '\0'), 0), kStatusSuccess);
    CHECK(!t.open("Z:\\new") && t.status == kStatusUnrecognizedVolume);
    CHECK_EQ(t.write(again, superblock.substr(0, 512), 0), kStatusSuccess);
    t.close(again);                                                                 // without saying that it is done
    CHECK(!t.open("Z:\\new") && t.status == kStatusObjectNameNotFound);

    // The volume as a file: what cannot be done with it.
    CHECK(!t.create(kDisk + "5", kToRead, kCreate) && t.status == kStatusAccessDenied);
    CHECK(!t.open(kDisk + "5", kToRead, kDirectoryFile | kSync) && t.status == kStatusNotADirectory);
    CHECK_EQ(t.call("NtQueryInformationFile", {t.open(kDisk + "5"), t.block, t.buffer, 24, kFileStandard}), kStatusInvalidParameter);
    return 0;
}
TEST_CASE(formatting) { CHECK_EQ(with_drives<&formats>(), 0); }

static uint32_t sectors(X86Context& ctx, uint32_t) {
    Title t(ctx);
    const uint32_t disk = t.open(kDisk + "0", kToBoth, kSync, kShareAll);
    CHECK_EQ(t.read(disk, 512, 0x800), kStatusSuccess);
    CHECK(t.text(512) == std::string(512, '\0'));
    CHECK_EQ(t.write(disk, std::string(512, 'w'), 0x800), kStatusSuccess);          // where the start code notes whose the caches are
    CHECK_EQ(t.read(disk, 1024, 0x800), kStatusSuccess);
    CHECK(t.text(1024) == std::string(512, 'w') + std::string(512, '\0'));
    CHECK_EQ(xbox_test::load("user:xbox/Partition0.bin").size(), size_t(0xA00));
    CHECK_EQ(t.read(disk, 512, 0x400ll * 512), kStatusSuccess);                     // the first partition begins here
    CHECK(t.text(4) == "FATX");
    CHECK(!t.open(kDisk + "0\\x") && t.status == kStatusUnrecognizedVolume);
    // The disc, and the question whether it is a genuine one.
    const uint32_t disc = t.open("\\Device\\CdRom0", kToRead);
    const uint32_t request = c().memory(sizeof(ScsiPassThrough)), page = c().memory(28);
    ScsiPassThrough& s = *k().ptr<ScsiPassThrough>(request);
    s.Length = sizeof(ScsiPassThrough);
    s.DataLength = 28;
    s.DataBuffer = page;
    CHECK_EQ(t.call("NtDeviceIoControlFile", {disc, 0, 0, 0, t.block, kScsiDirect, request, 44, 0, 0}), kStatusSuccess);
    CHECK(c().byte(page + 9) == 0 && c().byte(page + 10) == 1 && c().byte(page + 11) == 1 && c().byte(page + 12) == 1 && c().byte(page + 13) == 0);
    CHECK_EQ(t.call("NtDeviceIoControlFile", {disc, 0, 0, 0, t.block, kCdromGetGeometry, 0, 0, t.buffer, 24}), kStatusSuccess);
    CHECK_EQ(k().ptr<Geometry>(t.buffer)->BytesPerSector, 2048u);
    CHECK_EQ(t.call("NtDeviceIoControlFile", {disc, 0, 0, 0, t.block, kCdromCheckVerify, 0, 0, 0, 0}), kStatusSuccess);
    CHECK_EQ(t.read(disc, 2048, 0), kStatusIoDeviceError);
    // Codes that nobody knows
    CHECK_EQ(t.call("NtDeviceIoControlFile", {disc, 0, 0, 0, t.block, 0x24ABC, 0, 0, 0, 0}), kStatusInvalidDeviceRequest);
    CHECK(c().said("00024ABC"));
    CHECK_EQ(t.call("NtFsControlFile", {disk, 0, 0, 0, t.block, 0x90ABC, 0, 0, 0, 0}), kStatusInvalidDeviceRequest);
    CHECK_EQ(t.call("NtDeviceIoControlFile", {0x7770, 0, 0, 0, t.block, kDiskGetGeometry, 0, 0, t.buffer, 24}), kStatusInvalidHandle);
    *k().ptr<int64_t>(t.buffer) = 0;
    c().word(t.buffer + 8) = 0x10000;
    CHECK_EQ(t.call("NtDeviceIoControlFile", {disk, 0, 0, 0, t.block, kDiskVerify, t.buffer, 16, 0, 0}), kStatusSuccess);
    CHECK_EQ(t.information, 0x10000u);
    return 0;
}
TEST_CASE(raw_sectors) { CHECK_EQ(with_drives<&sectors>(), 0); }

TEST_CASE(cache_size) {
    Console c;
    CHECK_EQ(c.call("FscGetCacheSize"), 16u);
    CHECK_EQ(c.call("FscSetCacheSize", {256}), 0u);
    CHECK_EQ(c.call("FscGetCacheSize"), 256u);
    CHECK_EQ(NtStatus(c.call("FscSetCacheSize", {2049})), kStatusInvalidParameter);
    c.call("FscInvalidateIdleBlocks");
    CHECK_EQ(c.call("FscGetCacheSize"), 256u);
}

TEST_MAIN_BEGIN
    RUN(the_start);
    RUN(home);
    RUN(what_they_say);
    RUN(a_full_disk);
    RUN(formatting);
    RUN(raw_sectors);
    RUN(cache_size);
TEST_MAIN_END
