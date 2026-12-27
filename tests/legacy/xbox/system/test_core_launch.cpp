// The ways out: who is told before the console stops, and how one executable starts another.
#include "test_core.hpp"
#include "hal/shutdown.hpp"
#include "nue_legacy/xbox/system/launch.hpp"
#include "xe/xe.hpp"

using namespace core_test;

struct Exit { uint32_t reason = 99; std::string launch; std::vector<uint8_t> page; int times = 0; };
static Exit t_exit;
static SystemConfig noting(SystemConfig config = {}) {
    t_exit = {};
    config.on_exit = [](uint32_t reason, const std::string& launch) { t_exit.reason = reason; t_exit.launch = launch; ++t_exit.times; };
    config.on_launch_data = [](std::span<const uint8_t> page) { t_exit.page.assign(page.begin(), page.end()); };
    return config;
}
static void call(X86Context& ctx, std::string_view name, std::initializer_list<uint32_t> arguments = {}) { t_console->call(ctx, name, arguments); }

// ---- the ways out
static uint32_t halts(X86Context& ctx, uint32_t) { call(ctx, "HalReturnToFirmware", {0}); return 0; }
static uint32_t restarts(X86Context& ctx, uint32_t) { call(ctx, "HalReturnToFirmware", {1}); return 0; }
static uint32_t fatal(X86Context& ctx, uint32_t) { call(ctx, "HalReturnToFirmware", {4}); return 0; }
static uint32_t switches_off(X86Context& ctx, uint32_t) { call(ctx, "HalInitiateShutdown"); return 0; }
static uint32_t by_the_controller(X86Context& ctx, uint32_t) { call(ctx, "HalWriteSMBusValue", {0x20, 0x02, 0, 0x80}); return 0; }
static uint32_t resets(X86Context& ctx, uint32_t) { call(ctx, "HalWriteSMBusValue", {0x20, 0x02, 0, 0x01}); return 0; }
static uint32_t ejects(X86Context& ctx, uint32_t) {
    call(ctx, "HalWriteSMBusValue", {0x20, 0x0C, 0, 0});    // the tray opens and closes, and nothing else happens
    call(ctx, "HalWriteSMBusValue", {0x20, 0x0C, 0, 1});
    call(ctx, "HalEnableSecureTrayEject");
    call(ctx, "HalWriteSMBusValue", {0x20, 0x0C, 0, 0});
    return 0;
}
template <auto Function> static uint32_t reason_of() {
    Running c(noting());
    CHECK_EQ(c.template run<Function>(), 0);
    CHECK(t_exit.times == 1 && t_exit.launch.empty() && t_exit.page.empty());
    return t_exit.reason;
}
TEST_CASE(reasons) {
    CHECK_EQ(reason_of<&halts>(), 0u);
    CHECK_EQ(reason_of<&restarts>(), 1u);
    CHECK_EQ(reason_of<&fatal>(), 4u);
    CHECK_EQ(reason_of<&switches_off>(), 0u);
    CHECK_EQ(reason_of<&by_the_controller>(), 0u);
    CHECK_EQ(reason_of<&resets>(), 1u);
    CHECK_EQ(reason_of<&ejects>(), 1u);
}

// ---- who wants to know
static std::string t_trace;
static uint32_t t_registrations;
static uint32_t registration(uint32_t n) { return t_registrations + n * 16; }
static void notified(X86Context& ctx, uint32_t which) {
    t_trace += char('a' + (which - t_registrations) / 16);
    CHECK_EQ(t_console->call(ctx, "HalIsResetOrShutdownPending") & 0xFF, 1u);
    if (which == registration(2)) call(ctx, "HalReturnToFirmware", {2});        // leaves on its own: the rest is not told
}
static void enter(X86Context& ctx, uint32_t n, int32_t priority) {
    Running& c = static_cast<Running&>(*t_console);
    *c.k.ptr<hal::ShutdownRegistration>(registration(n)) = {c.routine<&notified>("notified"), priority, {}};
    call(ctx, "HalRegisterShutdownNotification", {registration(n), 1});
}
static uint32_t leaves_word(X86Context& ctx, uint32_t) {
    t_registrations = t_console->memory(8 * 16);
    enter(ctx, 0, 0);
    enter(ctx, 1, 100);
    enter(ctx, 2, -7);
    enter(ctx, 3, 0);
    enter(ctx, 4, 50);
    enter(ctx, 5, -100);
    call(ctx, "HalRegisterShutdownNotification", {registration(4), 0});
    call(ctx, "HalRegisterShutdownNotification", {registration(4), 0});         // not there any more: nothing happens
    CHECK_EQ(t_console->call(ctx, "HalIsResetOrShutdownPending") & 0xFF, 0u);
    call(ctx, "HalReturnToFirmware", {1});
    return 0;
}
TEST_CASE(notifications) {
    t_trace.clear();
    Running c(noting());
    CHECK_EQ(c.run<&leaves_word>(), 0);
    CHECK_STR(t_trace.c_str(), "badc");                     // by priority, and those of one priority as they came
    CHECK(t_exit.times == 1 && t_exit.reason == 2);
}

// ---- another executable
static uint32_t launches(X86Context& ctx, uint32_t) {
    Console& c = *t_console;
    CHECK_EQ(c.word(c.variable("LaunchDataPage")), 0u);
    const uint32_t page = c.bridge.memory().allocate_contiguous(4096);
    c.word(c.variable("LaunchDataPage")) = page;
    xe::LaunchDataPage& p = *c.k.ptr<xe::LaunchDataPage>(page);
    p.TitleId = 0x4E550001;
    std::strcpy(p.Path, "\\Device\\CdRom0;media\\level2.xbe");
    p.Data[0] = 11;
    p.Data[3071] = 22;
    call(ctx, "HalReturnToFirmware", {2});
    return 0;
}
static uint32_t second(X86Context& ctx, uint32_t) {
    Console& c = *t_console;
    const uint32_t page = c.word(c.variable("LaunchDataPage"));
    CHECK(page >= kRamBegin && page < kRamBegin + kRamRetail);
    const xe::LaunchDataPage& p = *c.k.ptr<xe::LaunchDataPage>(page);
    CHECK(p.TitleId == 0x4E550001 && p.Data[0] == 11 && p.Data[1] == 0 && p.Data[3071] == 22);
    CHECK(c.k.text(*c.k.ptr<AnsiString>(c.variable("XeImageFileName"))) == "\\Device\\CdRom0\\media\\level2.xbe");
    c.bridge.memory().free_contiguous(page);                // as the start code of a title does when it has read it
    c.word(c.variable("LaunchDataPage")) = 0;
    call(ctx, "HalReturnToFirmware", {2});
    return 0;
}
// As the head of launch.hpp describes it: a bridge for each.
TEST_CASE(two_executables) {
    SystemConfig config = noting();
    { Running c(config); CHECK_EQ(c.run<&launches>(), 0); }
    CHECK(t_exit.reason == 2 && t_exit.launch == "\\Device\\CdRom0;media\\level2.xbe" && t_exit.page.size() == 4096);
    NextTitle next;
    CHECK(next_title(config, t_exit.launch, next));
    CHECK(next.executable == "media/level2.xbe" && next.file == "data:media/level2.xbe");
    config = noting(config);
    config.executable = next.executable;
    config.launch_data.assign(4096, 0);
    xe::LaunchDataPage page{};
    page.TitleId = 0x4E550001;
    page.Data[0] = 11;
    page.Data[3071] = 22;
    std::memcpy(config.launch_data.data(), &page, sizeof(page));
    { Running c(config); CHECK_EQ(c.run<&second>(), 0); }
    CHECK(t_exit.reason == 2 && t_exit.launch.empty() && t_exit.page.empty());  // no page: it just ends
}
static uint32_t wrong_page(X86Context& ctx, uint32_t) {
    t_console->word(t_console->variable("LaunchDataPage")) = 0x7FF00000;
    call(ctx, "HalReturnToFirmware", {2});
    return 0;
}
TEST_CASE(page_that_is_not_there) {
    Running c(noting());
    CHECK_EQ(c.run<&wrong_page>(), 0);
    CHECK(t_exit.times == 1 && t_exit.launch.empty() && c.said("LaunchDataPage points at 7FF00000"));
}

TEST_CASE(paths) {
    const SystemConfig config{.disc = "disc:", .hard_disk = "save:xbox/"};
    const auto is = [&](std::string_view launch, std::string_view executable, std::string_view file) {
        NextTitle n;
        const bool good = next_title(config, launch, n) && n.executable == executable && n.file == file;
        if (!good) std::printf("  %s: %s, %s\n", std::string(launch).c_str(), n.executable.c_str(), n.file.c_str());
        return good;
    };
    CHECK(is("\\Device\\CdRom0;default.xbe", "default.xbe", "disc:default.xbe"));
    CHECK(is("\\Device\\CdRom0\\;default.xbe", "default.xbe", "disc:default.xbe"));
    CHECK(is("\\device\\cdrom0\\Demos\\One;One.xbe", "Demos/One/One.xbe", "disc:Demos/One/One.xbe"));
    CHECK(is("\\??\\D:\\a.xbe", "a.xbe", "disc:a.xbe"));
    CHECK(is("D:\\b/a.xbe", "b/a.xbe", "disc:b/a.xbe"));
    CHECK(is("\\Device\\Harddisk0\\partition1\\TDATA\\4e550001;x\\y.xbe", "\\Device\\Harddisk0\\partition1\\TDATA\\4e550001\\x\\y.xbe", "save:xbox/Partition1/TDATA/4e550001/x/y.xbe"));
    NextTitle n;
    for (const char* wrong : {"", ";", "\\Device\\CdRom0", "\\Device\\CdRom0;", "\\Device\\CdRom01;a.xbe", "\\Device\\MU_0;a.xbe", "\\Device\\Harddisk0;a.xbe", "\\Device\\Harddisk0\\Partition0;a.xbe",
                              "\\Device\\Harddisk0\\Partition6;a.xbe", "\\Device\\Harddisk0\\Partition12;a.xbe", "\\Device\\Harddisk0\\Partition1", "xboxdash.xbe"})
        CHECK(!next_title(config, wrong, n));
}

TEST_MAIN_BEGIN
    RUN(reasons);
    RUN(notifications);
    RUN(two_executables);
    RUN(page_that_is_not_there);
    RUN(paths);
TEST_MAIN_END
