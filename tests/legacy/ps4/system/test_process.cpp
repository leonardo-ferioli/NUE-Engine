// The process as a title sees it: errno, random numbers, what the kernel says about itself, system calls, the messages for developers; and a title of three images that loads one
// of them by name while it runs, asks modules for functions, and ends with `exit`. The images are written here and their "recompiled" functions are C++ in the shape the
// recompiler gives them. It also writes the image that the test of nue_ps4_imports reads.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "process/format.hpp"
#include "process/types.hpp"

#include "nue/core.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::system::process;                      // the structures
using nue::ps4test::ImageKind;
using nue::ps4test::ImageWriter;
using nue::ps4test::SymbolKind;
using FileBytes = nue::ps4test::Bytes;
namespace fs = std::filesystem;

template <class R = int32_t, class... A> static R k(const char* name, A... arguments) { return guest::import<R>("libkernel", name, arguments...); }
template <class... A> static bool posix_fails(int32_t error, const char* name, A... arguments) {              // -1 and errno
    services().set_errno(0);
    const int64_t got = k(name, arguments...);
    if (got == -1 && services().get_errno() == error) return true;
    std::printf("  %s answers %lld with errno %d, not %d\n", name, static_cast<long long>(got), services().get_errno(), error);
    return false;
}
static bool says(const std::string& text, const std::string& words) {
    if (text.find(words) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), words.c_str());
    return false;
}
template <class F> static std::string stopped_by(F&& call) {            // the text the title stops with; its registers are as before
    X64Context& c = current();
    const X64Context before = c;
    std::string text;
    {
        guest::Stops stops;
        try { call(); } catch (const guest::Stopped& s) { text = s.text; }
    }
    c = before;
    return text;
}
static uint64_t address(const void* p) { return reinterpret_cast<uint64_t>(p); }

// ---------------------------------------------------------------------------------------------------- small answers
TEST_CASE(errors) {
    int32_t* const mine = k<int32_t*>("__error");
    *mine = 5;
    CHECK_EQ(services().get_errno(), 5);
    services().set_errno(6);
    CHECK(*mine == 6 && k<int32_t*>("__error") == mine);
    std::thread([&] { CHECK(k<int32_t*>("__error") != mine && services().get_errno() == 0); }).join();
    CHECK_EQ(*mine, 6);
    CHECK_EQ(k("sceKernelError", kENOENT), kernel_error(kENOENT));
    CHECK_EQ(k("sceKernelError", 0), 0);
}

TEST_CASE(random_numbers) {
    uint8_t a[100] = {}, b[100] = {};
    k<void>("arc4random_buf", a, uint64_t(100));
    k<void>("arc4random_buf", b, uint64_t(100));
    CHECK(std::memcmp(a, b, 100) != 0 && std::count(a, a + 100, 0) < 20);
    unsigned seen = 0;
    for (int i = 0; i < 300; ++i) { const uint32_t v = k<uint32_t>("arc4random_uniform", 5u); CHECK(v < 5); seen |= 1u << v; }
    CHECK_EQ(seen, 31u);
    CHECK_EQ(k<uint32_t>("arc4random_uniform", 1u), 0u);
    Uuid one{}, two{};
    CHECK(k("sceKernelUuidCreate", &one) == 0 && k("sceKernelUuidCreate", &two) == 0 && std::memcmp(&one, &two, sizeof one) != 0);
    CHECK(one.time_high_and_version >> 12 == 4 && one.clock_high_and_variant >> 6 == 2);
    CHECK_EQ(k("sceKernelUuidCreate", uint64_t(0)), kernel_error(kEINVAL));
    CHECK_EQ(guest::import<int32_t>("libSceRandom", "sceRandomGetRandomNumber", a, uint64_t(64)), 0);
    CHECK_EQ(uint32_t(guest::import<int32_t>("libSceRandom", "sceRandomGetRandomNumber", a, uint64_t(65))), 0x817C0016u);
}

TEST_CASE(what_the_kernel_says) {
    uint32_t number = 0;
    uint64_t bytes = 4, large = 0;
    const int32_t processors[2] = {6, 3};
    CHECK(k("sysctl", processors, 2u, &number, &bytes, uint64_t(0), uint64_t(0)) == 0 && number == 8 && bytes == 4);
    CHECK(k("sysctlbyname", "hw.pagesize", &number, &bytes, uint64_t(0), uint64_t(0)) == 0 && number == 16384);
    CHECK(posix_fails(kEPERM, "sysctlbyname", "hw.pagesize", uint64_t(0), uint64_t(0), &number, uint64_t(4)));
    CHECK(posix_fails(kENOENT, "sysctlbyname", "hw.nothing", &number, &bytes, uint64_t(0), uint64_t(0)));
    bytes = 0;
    CHECK(k("sysctlbyname", "kern.ostype", uint64_t(0), &bytes, uint64_t(0), uint64_t(0)) == 0 && bytes == 8);           // how long it is
    char text[8] = "???????";
    bytes = 4;
    CHECK(posix_fails(kENOMEM, "sysctlbyname", "kern.ostype", text, &bytes, uint64_t(0), uint64_t(0)));
    CHECK(bytes == 4 && std::memcmp(text, "Free???", 8) == 0);
    bytes = 8;
    CHECK(k("sysctlbyname", "kern.ostype", text, &bytes, uint64_t(0), uint64_t(0)) == 0 && std::string(text) == "FreeBSD");
    int32_t mib[4] = {};
    uint64_t count = 4;
    CHECK(k("sysctlnametomib", "machdep.tsc_freq", mib, &count) == 0 && count == 2);
    bytes = 8;
    CHECK(k("sysctl", mib, uint32_t(count), &large, &bytes, uint64_t(0), uint64_t(0)) == 0 && large == k<uint64_t>("sceKernelGetCpuFrequency"));
    uint8_t noise[300] = {};
    bytes = sizeof noise;
    CHECK(k("sysctlbyname", "kern.arandom", noise, &bytes, uint64_t(0), uint64_t(0)) == 0 && bytes == 256 && std::count(noise, noise + 256, 0) < 40 && noise[256] == 0);

    CHECK(k<int64_t>("sysconf", 47) == 16384 && k<int64_t>("sysconf", 58) == 8 && posix_fails(kEINVAL, "sysconf", 9999));
    ResourceLimit limit{};
    CHECK(k("getrlimit", 8, &limit) == 0 && limit.now == k("getdtablesize") && limit.most == limit.now);
    CHECK(posix_fails(kEINVAL, "getrlimit", 13, &limit));
    int64_t usage[18];
    std::fill_n(usage, 18, -1);
    CHECK(k("getrusage", 0, usage) == 0 && usage[0] >= 0 && usage[1] < 1'000'000 && usage[17] == 0);

    SoftwareVersion version{sizeof version, {}, 0};
    CHECK(k("sceKernelGetSystemSwVersion", &version) == 0 && version.number == 0x09000001);
    CHECK_STR(version.text, " 9.000.001");
    CHECK(k("sceKernelIsNeoMode") == 0 && k("sceKernelIsCEX") == 1 && k("sceKernelIsDevKit") == 0 && k("sceKernelIsAddressSanitizerEnabled") == 0);
    CHECK_EQ(k("sceKernelGetCpumode"), 5);                              // seven processors: param.sfo says so
    AppInfo app{};
    CHECK(k("sceKernelGetAppInfo", k("getpid"), &app) == 0 && std::string(app.title_id) == "NUET00001" && app.has_param_sfo == 1);
    CHECK_EQ(k("sceKernelGetAppInfo", 1, &app), kernel_error(kEPERM));

    const uint64_t guard = x64_load_plain<uint64_t>(resolve_import("libkernel", nid_of("__stack_chk_guard"), false));
    CHECK(guard != 0 && (guard & 0xFF) == 0);
    uint8_t id[17] = {}, same[17] = {};
    id[16] = 0xEE;
    CHECK(k("sceKernelGetOpenPsId", id) == 0 && guest::import<int32_t>("libSceOpenPsId", "sceKernelGetOpenPsId", same) == 0);
    CHECK(std::memcmp(id, same, 16) == 0 && id[16] == 0xEE);
}

// ---------------------------------------------------------------------------------------------------- messages
static std::vector<std::string> g_said;
static void NUE_CALL listen(void*, const nue_log_record* r) { if (std::string(r->tag) == "title") g_said.push_back(r->message); }

template <class... A> static std::string formatted(const char* text, A... arguments) {          // each argument in 8 bytes on the stack, as behind the registers
    std::vector<uint64_t> words;
    [[maybe_unused]] const auto put = [&](auto v) { uint64_t w = 0; std::memcpy(&w, &v, sizeof v); words.push_back(w); };
    (put(arguments), ...);
    words.push_back(0);
    GuestVaList list{48, 176, address(words.data()), 0};
    VarArgs all(list);
    return format(text, all);
}
static bool is(const std::string& got, const char* wanted) {
    if (got == wanted) return true;
    std::printf("  \"%s\" is not \"%s\"\n", got.c_str(), wanted);
    return false;
}
TEST_CASE(messages) {
    CHECK(is(formatted("%d %5u|%-5s|%05.1f|%llx %c %p 100%%", -3, 42u, "ab", 2.5, uint64_t(0x1234567890), 'z', uint64_t(0x10)), "-3    42|ab   |002.5|1234567890 z 0x10 100%"));
    CHECK(is(formatted("%.3s|%*d|%-*d|%hhd|%hu|%+d|%#x|%s", "abcdef", 4, 7, 4, 7, 300, 65537, 5, 255, static_cast<const char*>(nullptr)), "abc|   7|7   |44|1|+5|0xff|(null)"));
    CHECK(is(formatted("%ls %lc %zu %n%i", U"a\u00F1o", uint32_t(0x20AC), uint64_t(1) << 40, uint64_t(0), 9), "a\xC3\xB1o \xE2\x82\xAC 1099511627776 9"));
    CHECK(is(formatted("%Lf %d", 1.0, 2), "? %d"));
    CHECK(is(formatted("50%"), "50"));

    nue_log_sink_desc sink{};
    sink.struct_size = sizeof sink;
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.min_level = NUE_LOG_TRACE;
    sink.callback = &listen;
    nue_log_sink_id heard = 0;
    nue_log_set_level(NUE_LOG_INFO);
    CHECK_EQ(nue_log_add_sink(&sink, &heard), NUE_OK);
    CHECK_EQ(k("sceKernelPrintf", "value %d %s %.2f\n", 7, "text", 0.25), 18);
    CHECK(k("sceKernelDebugOutText", 0, "half ") == 0 && k("sceKernelDebugOutText", 0, "a line\nand") == 0 && k("sceKernelDebugOutText", 0, " more\n") == 0);
    CHECK(g_said == (std::vector<std::string>{"value 7 text 0.25", "half a line", "and more"}));

    CHECK_EQ(k("sceKernelDebugRaiseException", 0xA0020007u, uint64_t(0)), 0);
    CHECK_EQ(k("sceKernelDebugRaiseException", 0x80990001u, uint64_t(1)), kernel_error(kEINVAL));
    CHECK(says(stopped_by([] { k("sceKernelDebugRaiseException", 0x80990001u, uint64_t(0)); }), "error 80990001"));
    CHECK(says(stopped_by([] { k<void>("__stack_chk_fail"); }), "wrote over the canary"));
    CHECK(says(stopped_by([] { k<void>("abort"); }), "abort"));
    nue_log_remove_sink(heard);
}

// ---------------------------------------------------------------------------------------------------- the syscall instruction
static uint64_t issue(X64Context& c, uint64_t number, uint64_t a = 0, uint64_t b = 0, uint64_t d = 0) {
    c.r[RAX] = number;
    c.r[RDI] = a;
    c.r[RSI] = b;
    c.r[RDX] = d;
    c.r[R10] = 0x10;
    c.r[R8] = c.r[R9] = c.r[RBX] = 0xB;
    x64_syscall(c);
    CHECK(c.r[RDI] == a && c.r[RSI] == b && c.r[RDX] == d && c.r[R10] == 0x10 && c.r[RBX] == 0xB);
    return c.r[RAX];
}
TEST_CASE(system_calls) {
    X64Context& c = current();
    const X64Context before = c;
    for (const uint64_t w : {0, 0, 0x123}) x64_push64(c, w);            // a caller, and room for a seventh argument
    const uint64_t top = c.r[RSP];
    services().set_errno(77);
    CHECK(issue(c, 20) == uint64_t(k("getpid")) && c.cf == 0);
    CHECK(issue(c, 6, uint64_t(-1)) == kEBADF && c.cf == 1);            // close: an errno with the carry, and the title's own errno is not touched
    CHECK_EQ(services().get_errno(), 77);
    CHECK(issue(c, 0, 20) == uint64_t(k("getpid")) && c.cf == 0);       // the number as an argument
    CHECK(issue(c, 198, 6, uint64_t(-1)) == kEBADF && c.cf == 1);
    uint64_t value = 0;
    CHECK(issue(c, 591, 0x2001, address("sceKernelUsleep"), address(&value)) == 0 && c.cf == 0 && value == guest::address_of("libkernel", "sceKernelUsleep"));
    CHECK(issue(c, 591, 0x2001, address("sceKernelNothing"), address(&value)) == kESRCH && c.cf == 1);
    CHECK(issue(c, 165, 128, address(&value)) == 0 && value == c.fs_base);
    CHECK(issue(c, 432, address(&value)) == 0 && value == current_thread().id);
    CHECK(issue(c, 432) == kEFAULT && c.cf == 1);
    CHECK_EQ(c.r[RSP], top);
    CHECK(says(stopped_by([&] { issue(c, 700); }), "system call 700, which this console does not have"));
    CHECK(says(stopped_by([&] { issue(c, 2); }), "system call 2 (fork) is not implemented"));
    c = before;
    CHECK_EQ(k<int64_t>("syscall", uint64_t(20)), int64_t(k("getpid")));
    CHECK(posix_fails(kEBADF, "syscall", uint64_t(6), int64_t(-1)));
}

// ---------------------------------------------------------------------------------------------------- a title of three images
struct Recompiled {                                                     // what the recompiler would have made of a file
    const char* name;
    std::vector<X64Entry> table;
    uint32_t count = 0;
    uint64_t image = 0;
    X64Module module{};
    const Module* loaded = nullptr;
    explicit Recompiled(const char* n) : name(n) {}
    uint64_t function(ImageWriter& w, const char* called, X64Function* f) {
        const uint64_t rva = w.function(called, FileBytes(16, 0x90));
        table.push_back({uint32_t(rva), f});
        return rva;
    }
    void load(ImageWriter& w, const char* path) {
        std::sort(table.begin(), table.end(), [](const X64Entry& a, const X64Entry& b) { return a.rva < b.rva; });
        count = uint32_t(table.size());
        module = {table.data(), &count, &image, name};
        const FileBytes file = w.finish().file;
        std::string error;
        loaded = load_module(file.data(), file.size(), {path, &module}, &error);
        CHECK_STR(error.c_str(), "");
        CHECK(loaded != nullptr);
    }
};
static Recompiled eboot("eboot"), needed("libneeded"), plugin("libplugin");
static uint64_t g_main = 0, g_at_exit = 0, g_plugin_add = 0, g_plugin_object = 0, g_pointer = 0;             // RVAs, and what the plugin's start was given
static std::string g_notes;                                             // what happened, in its order: one thread at a time
static void note(const char* what) { g_notes += std::string(what) + " "; }
static void back(X64Context& c, uint64_t answer) { c.r[RAX] = answer; c.r[RSP] += 8; }

// A function of the layer, called from the program's code: the return address is in its image.
template <class T> static uint64_t word(T v) {
    if constexpr (std::is_pointer_v<T>) return reinterpret_cast<uint64_t>(v);
    else return static_cast<uint64_t>(static_cast<int64_t>(v));
}
template <class... A> static uint64_t from(const Recompiled& caller, const char* library, const char* name, A... arguments) {
    X64Context& c = current();
    const uint64_t words[] = {word(arguments)..., 0}, top = c.r[RSP];
    constexpr unsigned order[] = {RDI, RSI, RDX, RCX, R8, R9};
    for (size_t i = 0; i < sizeof...(A); ++i) c.r[order[i]] = words[i];
    c.r[RSP] = (top - 128) & ~uint64_t(15);
    x64_push64(c, caller.image + 0x123);
    x64_call(c, guest::address_of(library, name));
    c.r[RSP] = top;
    return c.r[RAX];
}
template <class... A> static int32_t ask(const char* name, A... arguments) { return int32_t(from(eboot, "libkernel", name, arguments...)); }

static void needed_start(X64Context& c) { note("needed+"); back(c, 0); }
static void needed_end(X64Context& c) { note("needed-"); back(c, 0); }
static void plugin_start(X64Context& c) {
    const uint64_t size = c.r[RDI];
    g_pointer = c.r[RSI];
    note(size == 99 ? "refuses" : "plugin+");
    if (size != 99) CHECK_EQ(from(plugin, "libkernel", "__cxa_atexit", plugin.image + g_plugin_object, 5, plugin.image), 0u);
    back(c, size == 99 ? uint64_t(-5) : 40);
}
static void plugin_end(X64Context& c) {
    const bool usual = c.r[RDI] != 0;
    note(usual ? "plugin-" : "undone");
    if (usual) from(plugin, "libkernel", "__cxa_finalize", plugin.image);
    back(c, 7);
}
static void plugin_object(X64Context& c) { CHECK_EQ(c.r[RDI], 5); note("object"); back(c, 0); }
static void plugin_add(X64Context& c) { back(c, c.r[RDI] + 1000); }
static void at_exit(X64Context& c) { note("handler"); back(c, 0); }

static void check_descriptions() {
    ModuleInfo info{};
    CHECK_EQ(ask("sceKernelGetModuleInfo", 0, &info), kernel_error(kEINVAL));                           // it has to say how large it is
    info.bytes = sizeof info;
    CHECK_EQ(ask("sceKernelGetModuleInfo", 0, &info), 0);
    CHECK_STR(info.name, "eboot.bin");
    CHECK(info.segment_count == 3 && info.segments[0].address == eboot.image && info.segments[0].protection == 5 && info.segments[1].protection == 3 && info.segments[2].protection == 1);
    info.bytes = sizeof info;
    CHECK_EQ(ask("sceKernelGetModuleInfo", plugin.loaded->handle, &info), kernel_error(kESRCH));        // there, and not loaded by the title
    ModuleInfoEx more{};
    CHECK_EQ(ask("sceKernelGetModuleInfoFromAddr", eboot.image + g_main, 1, &more), 0);
    CHECK(more.handle == 0 && more.tls_module == eboot.loaded->tls_module && more.eh_frame_hdr == eboot.loaded->eh_frame_hdr && std::string(more.name) == "eboot.bin");
    CHECK_EQ(ask("sceKernelGetModuleInfoFromAddr", eboot.image + g_main, 2, &more), kernel_error(kESRCH));      // code, not data
    ModuleInfoForUnwind unwind{};
    unwind.bytes = sizeof unwind;
    CHECK_EQ(ask("sceKernelGetModuleInfoForUnwind", needed.image, 1, &unwind), 0);
    CHECK(std::string(unwind.name) == "libneeded.prx" && unwind.eh_frame == needed.loaded->eh_frame && unwind.code == needed.image && unwind.code_bytes != 0);

    int32_t handles[16] = {};
    uint64_t count = 0;
    CHECK_EQ(ask("sceKernelGetModuleList", handles, 1, &count), kernel_error(kENOMEM));
    CHECK_EQ(ask("sceKernelGetModuleList", handles, 16, &count), 0);
    const auto has = [&](int32_t h) { return std::find(handles, handles + count, h) != handles + count; };
    CHECK(count >= 3 && count <= 16 && handles[0] == 0 && has(needed.loaded->handle) && has(0x2001) && !has(plugin.loaded->handle));
}

static void check_modules() {
    int32_t answer = 1234;
    const auto load = [&](const char* path, uint64_t size) { return ask("sceKernelLoadStartModule", path, size, uint64_t(0x5555), 0, uint64_t(0), &answer); };
    uint64_t function = 0;
    CHECK_EQ(load("/app0/plugins/none.prx", 4), kernel_error(kENOENT));
    CHECK_EQ(ask("sceKernelLoadStartModule", "", 0, uint64_t(0), 0, uint64_t(0), &answer), kernel_error(kEINVAL));
    CHECK_EQ(answer, 1234);
    CHECK_EQ(load("/app0/plugins/libplugin.prx", 99), kernel_error(kEINVAL));
    CHECK(answer == -5 && !plugin.loaded->started);
    const int32_t handle = load("/app0/plugins/libplugin.prx", 4);
    CHECK(handle == plugin.loaded->handle && answer == 40 && g_pointer == 0x5555 && plugin.loaded->started);
    CHECK_EQ(load("libplugin.prx", 4), handle);                         // the second time it only counts
    CHECK_EQ(ask("sceKernelDlsym", handle, "plugin_add", &function), 0);
    CHECK(function == plugin.image + g_plugin_add && call_guest<uint64_t>(current(), function, 5) == 1005);
    CHECK_EQ(ask("sceKernelDlsym", handle, "plugin_subtract", &function), kernel_error(kESRCH));
    ModuleInfoEx more{};
    more.bytes = sizeof more;
    CHECK(ask("sceKernelGetModuleInfoInternal", handle, &more) == 0 && more.references == 2 && std::string(more.name) == "libplugin.prx");
    const auto unload = [&](int32_t h) { return ask("sceKernelStopUnloadModule", h, 4, uint64_t(0), 0, uint64_t(0), &answer); };
    CHECK(unload(handle) == 0 && plugin.loaded->started && answer == 40);
    CHECK(unload(handle) == 0 && !plugin.loaded->started && answer == 7);
    CHECK_EQ(unload(handle), kernel_error(kESRCH));
    CHECK(unload(needed.loaded->handle) == 0 && needed.loaded->started);                               // the program needs it: it stays
    CHECK_EQ(unload(0), kernel_error(kEINVAL));

    // the console's own: nothing to load, and all the same a handle, and functions by name
    CHECK_EQ(load("libkernel.sprx", 0), 0x2001);
    const int32_t random = load("/system/common/lib/libSceRandom.sprx", 0);
    CHECK(random > 0x2001 && ask("sceKernelDlsym", random, "sceRandomGetRandomNumber", &function) == 0);
    CHECK_EQ(function, guest::address_of("libSceRandom", "sceRandomGetRandomNumber"));
    CHECK_EQ(ask("sceKernelDlsym", random, "sceKernelUsleep", &function), kernel_error(kESRCH));
    CHECK(ask("sceKernelDlsym", 0x2001, "getpid", &function) == 0 && function == guest::address_of("libkernel", "getpid"));
    CHECK_EQ(ask("sceKernelDlsym", 0x2FFF, "getpid", &function), kernel_error(kESRCH));

    // and by number
    const auto number = [](const char* what, uint32_t id) { return uint32_t(from(eboot, "libSceSysmodule", what, uint64_t(id))); };
    CHECK_EQ(number("sceSysmoduleIsLoaded", 0xBA), 0x805A1001u);
    CHECK(number("sceSysmoduleLoadModule", 0xBA) == 0 && number("sceSysmoduleIsLoaded", 0xBA) == 0 && number("sceSysmoduleUnloadModule", 0xBA) == 0);
    CHECK_EQ(number("sceSysmoduleUnloadModule", 0xBA), 0x805A1001u);
    CHECK_EQ(number("sceSysmoduleLoadModule", 0), 0x805A1000u);
    CHECK_EQ(number("sceSysmoduleLoadModule", 0x38), 0x80020002u);      // one that the title would bring
}

static void eboot_main(X64Context& c) {
    note("main");
    uint32_t sdk = 0;
    CHECK(from(eboot, "libkernel", "sceKernelGetProcParam") == eboot.loaded->process_param && eboot.loaded->process_param != 0);
    CHECK(ask("sceKernelGetCompiledSdkVersion", &sdk) == 0 && sdk == 0x05508001);
    const int32_t processor = ask("sceKernelGetCurrentCpu");
    CHECK(processor >= 0 && processor < 7 && ask("sceKernelGetCurrentCpu") == processor);
    const TlsIndex mine{eboot.loaded->tls_module, 4}, nobodys{99, 0};
    CHECK_EQ(x64_load_plain<uint32_t>(from(eboot, "libkernel", "__tls_get_addr", &mine)), 22u);
    CHECK(says(stopped_by([&] { from(eboot, "libkernel", "__tls_get_addr", &nobodys); }), "the number 99 (__tls_get_addr, called from eboot.bin+123)"));
    check_descriptions();
    check_modules();
    CHECK_EQ(ask("atexit", eboot.image + g_at_exit), 0);
    ask("exit", 37);
    CHECK(says("", "the program does not go on behind its end"));
    back(c, 0);
}

static int g_told = 0;
TEST_CASE(title) {
    ImageWriter p(ImageKind::SharedObject, "libplugin");
    p.init(plugin.function(p, "init", &plugin_start));
    p.fini(plugin.function(p, "fini", &plugin_end));
    g_plugin_object = plugin.function(p, "object", &plugin_object);
    g_plugin_add = plugin.function(p, "plugin_add", &plugin_add);
    p.export_symbol("plugin_add", g_plugin_add);
    plugin.load(p, "/app0/plugins/libplugin.prx");
    ImageWriter n(ImageKind::SharedObject, "libneeded");
    n.init(needed.function(n, "init", &needed_start));
    n.fini(needed.function(n, "fini", &needed_end));
    needed.load(n, "/app0/sce_module/libneeded.prx");
    ImageWriter w(ImageKind::Program, "eboot");
    g_main = eboot.function(w, "main", &eboot_main);
    g_at_exit = eboot.function(w, "at_exit", &at_exit);
    w.function("room", FileBytes(0x200, 0x90), {.unwind = false});
    w.entry(g_main);
    w.need("libneeded.prx");
    FileBytes initial;
    for (const uint32_t v : {21u, 22u}) nue::ps4test::append(initial, v);
    w.thread_storage(initial, 24, 8);
    eboot.load(w, "/app0/eboot.bin");
    if (!eboot.loaded || !needed.loaded || !plugin.loaded) return;
    std::string error;
    CHECK(link_modules(&error));
    CHECK_STR(error.c_str(), "");

    set_exit_handler([](int code) { g_told = code; exit_thread(0); });
    CHECK(start_title({}));
    int code = -1;
    CHECK(wait_title(100'000, &code));
    CHECK(code == 37 && g_told == 37);
    CHECK_STR(g_notes.c_str(), "needed+ main refuses undone plugin+ plugin- object handler needed- ");
}

// ---------------------------------------------------------------------------------------------------- for the test of nue_ps4_imports (CMakeLists.txt of the module)
TEST_CASE(image_for_the_tool) {
    const char* const path = std::getenv("NUE_PS4_WRITTEN_IMAGE");
    if (!path) return;
    ImageWriter w(ImageKind::SharedObject, "libimports");
    w.import("libkernel", "libkernel", "sceKernelGetProcParam");
    w.import("libkernel", "libkernel", "__stack_chk_guard", SymbolKind::Data);
    w.import("libkernel", "libkernel", "sceKernelSetProcessProperty");
    w.import("libkernel", "libkernel", "sceKernelTerminateProcess");
    w.import("libSceRandom", "libSceRandom", "sceRandomGetRandomNumber");
    w.import("libNobody", "libNobody", "nobodyHasThis");
    w.import("libimports", "libimports", "brought");
    w.export_symbol("brought", w.function("brought", FileBytes(16, 0x90)));
    const FileBytes file = w.finish().file;
    std::ofstream out(fs::path(path), std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    CHECK(out.good());
}

static std::string param_sfo() {                                        // TITLE_ID and ATTRIBUTE
    std::string f;
    const auto number = [&](uint32_t v, int bytes = 4) { for (int i = 0; i < bytes; ++i) f += char(v >> (8 * i) & 0xFF); };
    const auto text = [&](const char* s, size_t room) { std::string t(s); t.resize(room); f += t; };
    number(0x46535000); number(0x101); number(20 + 2 * 16); number(20 + 2 * 16 + 20); number(2);
    number(0, 2); number(0x0404, 2); number(4); number(4); number(0);
    number(10, 2); number(0x0204, 2); number(10); number(16); number(4);
    text("ATTRIBUTE", 10); text("TITLE_ID", 10);
    number(1u << 16); text("NUET00001", 16);
    return f;
}

TEST_MAIN_BEGIN
    const fs::path folder = fs::temp_directory_path() / ("nue ps4 process " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(folder / "sce_sys");
    std::ofstream(folder / "sce_sys" / "param.sfo", std::ios::binary) << param_sfo();
    const std::u8string app = folder.generic_u8string();
    SystemConfig config;
    config.roots = {{"/app0", std::string(app.begin(), app.end()) + "/", false}};
    add_system(config);
    RUN(errors);
    RUN(random_numbers);
    RUN(what_the_kernel_says);
    RUN(messages);
    RUN(system_calls);
    RUN(title);
    RUN(image_for_the_tool);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
TEST_MAIN_END
