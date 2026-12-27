// What stands in the variables that a title reads without a call.
#include "test_core.hpp"
#include "hal/smbus.hpp"

#include <algorithm>

using namespace core_test;

static std::string text(Console& c, std::string_view name) {
    const AnsiString s = *c.k.ptr<AnsiString>(c.variable(name));
    CHECK(s.MaximumLength > s.Length && c.byte(s.Buffer + s.Length) == 0);      // C code takes it for one of its strings
    return std::string(c.k.text(s));
}
static bool all(Console& c, std::string_view name, size_t bytes, uint8_t value) {
    const uint8_t* p = &c.byte(c.variable(name));
    return std::all_of(p, p + bytes, [&](uint8_t b) { return b == value; });
}

TEST_CASE(of_a_console_that_was_sold) {
    Console c;
    CHECK(c.byte(c.variable("KdDebuggerEnabled")) == 0 && c.byte(c.variable("KdDebuggerNotPresent")) == 1);
    CHECK(all(c, "KiBugCheckData", 20, 0));
    CHECK_EQ(c.word(c.variable("XboxHardwareInfo")), 0u);
    CHECK_EQ(c.byte(c.variable("XboxHardwareInfo") + 4), 0xA2);
    const uint16_t* version = c.k.ptr<uint16_t>(c.variable("XboxKrnlVersion"));
    CHECK(version[0] == 1 && version[1] == 0 && version[2] == 5838 && version[3] == 1);
    CHECK_EQ(c.word(c.variable("LaunchDataPage")), 0u);
    CHECK(text(c, "XeImageFileName") == "\\Device\\CdRom0\\default.xbe");
    CHECK_EQ(c.word(c.variable("HalDiskCachePartitionCount")), 3u);
    CHECK(text(c, "HalDiskModelNumber") == "NUE HARD DISK" && text(c, "HalDiskSerialNumber") == "NUE000000000000");
    CHECK_EQ(c.word(c.variable("HalBootSMCVideoMode")), 1u);                    // component cable
    CHECK(all(c, "IdexChannelObject", 264, 0));
    // NUE has no keys.
    for (const char* key : {"XboxEEPROMKey", "XboxHDKey", "XboxSignatureKey", "XboxLANKey"}) CHECK(all(c, key, 16, 0));
    CHECK(all(c, "XboxAlternateSignatureKeys", 256, 0) && all(c, "XePublicKeyData", 284, 0));
}

TEST_CASE(of_the_host_program) {
    SystemConfig config;
    config.executable = "Media/Level2.xbe";
    config.av_pack = 6;
    config.serial = "123456789012";
    config.eeprom_key.fill(1);
    config.hard_disk_key.fill(2);
    config.signature_key.fill(3);
    config.lan_key.fill(4);
    config.alternate_signature_keys.fill(5);
    config.public_key.fill(6);
    Console c(config);
    CHECK(text(c, "XeImageFileName") == "\\Device\\CdRom0\\Media\\Level2.xbe");
    CHECK(text(c, "HalDiskSerialNumber") == "NUE123456789012");
    CHECK_EQ(c.word(c.variable("HalBootSMCVideoMode")), 4u);
    CHECK(all(c, "XboxEEPROMKey", 16, 1) && all(c, "XboxHDKey", 16, 2) && all(c, "XboxSignatureKey", 16, 3) && all(c, "XboxLANKey", 16, 4));
    CHECK(all(c, "XboxAlternateSignatureKeys", 256, 5) && all(c, "XePublicKeyData", 284, 6));
    // The kernel's numbers of the cables and the controller's.
    static constexpr uint8_t kCables[] = {7, 6, 3, 0, 1, 2, 4, 7};
    for (uint32_t pack = 0; pack < 8; ++pack) CHECK_EQ(hal::cable_of(pack), kCables[pack]);

    config.executable = "\\Device\\Harddisk0\\Partition1\\TDATA\\4e550001\\more.xbe";
    Console other(config);
    CHECK(text(other, "XeImageFileName") == config.executable);
}

// OBJECT_TYPE: five procedures, where a wait finds the header, four letters.
TEST_CASE(object_types) {
    static constexpr struct { const char *name, *tag; int header; } kTypes[] = {
        {"ExEventObjectType", "Evev", 0}, {"ExMutantObjectType", "Muta", 0}, {"ExSemaphoreObjectType", "Sema", 0}, {"ExTimerObjectType", "Time", 0}, {"IoCompletionObjectType", "Comp", 0},
        {"IoDeviceObjectType", "Devi", -1}, {"IoFileObjectType", "File", 0x3C}, {"ObDirectoryObjectType", "Dire", -1}, {"ObSymbolicLinkObjectType", "Symb", -1}, {"PsThreadObjectType", "Thre", 0},
    };
    Console c;
    for (const auto& t : kTypes) {
        const uint32_t at = c.variable(t.name);
        CHECK(std::memcmp(&c.byte(at + 24), t.tag, 4) == 0);
        CHECK(c.word(at) == c.variable("ExAllocatePoolWithTag") && c.word(at + 4) == c.variable("ExFreePool"));
        if (t.header >= 0) { CHECK_EQ(c.word(at + 20), uint32_t(t.header)); continue; }
        CHECK(int32_t(c.word(at + 20)) < 0);                                    // an address, and there is an event that is always signaled
        CHECK_EQ(c.k.ptr<KEvent>(c.word(at + 20))->Header.SignalState, 1);
    }
}

// The kernel's own tables: what they point at is there.
TEST_CASE(internals) {
    Console c;
    const uint32_t data = c.variable("MmGlobalData");
    for (uint32_t n = 0; n < 8; ++n) CHECK(c.bridge.memory().mapped(c.word(data + 4 * n), 4));
    CHECK_EQ(c.word(c.word(data + 8)), c.bridge.memory().free_pages());
    CHECK_EQ(c.k.ptr<RtlCriticalSection>(c.word(data + 16))->LockCount, -1);
    const uint32_t handles = c.variable("ObpObjectHandleTable");
    CHECK(c.word(handles) == 0 && c.word(handles + 12) == handles + 16);
}
static uint32_t allocates(X86Context&, uint32_t) {
    Console& c = *t_console;
    const uint32_t pages = c.word(c.variable("MmGlobalData") + 8), before = c.word(pages);
    CHECK(c.bridge.memory().allocate_contiguous(10 * kPage) != 0);
    c.bridge.processor().block(c.clock.now() + 2'000'000);
    CHECK_EQ(before - c.word(pages), 10u);
    return 0;
}
TEST_CASE(free_pages) {
    Running c;
    CHECK_EQ(c.run<&allocates>(), 0);
}

TEST_MAIN_BEGIN
    RUN(of_a_console_that_was_sold);
    RUN(of_the_host_program);
    RUN(object_types);
    RUN(internals);
    RUN(free_pages);
TEST_MAIN_END
