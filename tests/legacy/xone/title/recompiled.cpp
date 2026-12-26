// A test program recompiled: loads its images, runs from the entry point, and its report must be the one the same source writes on Windows (second argument:
// that program; without it, or on another system, the report is compared with <name>_expected.txt).   recompiled title|cxx|thrown|missing [<program>]
#include "x64_exceptions.h"
#include "cxx.h"
#include "helper.h"
#include "missing.h"
#include "thrown.h"
#include "title.h"

#include "nue_legacy/xone/exceptions.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/loader.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_test.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace xone = nue::legacy::xone;
NUE_XONE_CHECK_CONTEXT();

void x64_call(X64Context& c, u64 target) { xone::bridge::call(c, target); }
void x64_trap(X64Context& c, u64 address, const char* why) { xone::trap(c, address, why); }
void x64_cpuid(X64Context& c) { xone::cpuid(c); }
u64 x64_rdtsc() { return xone::rdtsc(); }
void x64_unhandled(X64Context&, u32 code, const char* type, const char* why) { xone::fatal("exception %x %s: %s", code, type ? type : "", why); }

// Where the build left it, unless the environment says that it was moved (run_arm64.py).
static std::filesystem::path folder_of(const char* name, const char* built) { const char* moved = std::getenv(name); return moved ? moved : built; }
static std::string read_text(const std::filesystem::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::string read_lines(const std::filesystem::path& p) { std::string s = read_text(p); std::erase(s, '\r'); return s; }
static const xone::Image* load(const char* file, const X64Module& module) {
    const std::string bytes = read_text(folder_of("NUE_XONE_TITLE_DIR", NUE_XONE_TITLE_DIR) / "console" / file);
    std::string error;
    const xone::Image* image = xone::load_image(bytes.data(), bytes.size(), {file, module.functions, *module.function_count, module.image}, &error);
    if (!image) std::printf("  FAIL %s\n", error.c_str());
    else x64_register(module);
    return image;
}
static std::string g_stop;
static void stopped(const char* text) { g_stop = text; std::printf("  stopped: %s\n", text); std::fflush(nullptr); std::_Exit(g_stop.find("absent.dll!not_there is not implemented (called from missing.exe+") == std::string::npos ? 5 : 0); }

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argc > 1 ? argv[1] : "title";
    const bool missing = which == "missing", thrown = which == "thrown", cxx = which == "cxx" || thrown;
    const auto folder = std::filesystem::temp_directory_path() / ("nue_xone_title_" + std::to_string(xone::rdtsc()));
    std::filesystem::create_directories(folder / "layer");
    std::filesystem::create_directories(folder / "system");
    xone::SystemConfig config;
    config.context_size = sizeof(X64Context);
    config.drives = {{'G', (folder / "layer").generic_string() + "/", true}};
    xone::configure(config);
    xone::set_guest_call(&x64_call_guest, &x64_start_guest);
    xone::set_exception_hooks({&x64_cxx_throw, [](X64Context& c, xone::CaughtException* out) {
        const X64Caught* e = x64_current_exception(c);
        if (e) *out = {e->code, e->object, e->throw_info, e->image};
        return e != nullptr;
    }, &x64_host_types});
    if (missing) xone::set_fatal_handler(stopped);
    const xone::Image* helper = cxx ? nullptr : load("helper.dll", helper_module);
    const xone::Image* title = missing ? load("missing.exe", missing_module) : thrown ? load("thrown.exe", thrown_module) : cxx ? load("cxx.exe", cxx_module) : load("title.exe", title_module);
    if ((!helper && !cxx) || !title) return 1;
    CHECK(xone::start_title(*title));
    int code = 0;
    CHECK(xone::wait_title(30000, &code));
    if (missing) { std::printf("  FAIL the program ended without calling what is missing\n"); return 1; }
    const int expected = thrown ? 46 : cxx ? 45 : 123;
    CHECK_EQ(code, expected);
    const std::string ours = read_lines(folder / "layer" / "report.txt");
    std::string real = read_lines(folder_of("NUE_XONE_EXPECTED", NUE_XONE_EXPECTED) / (which + "_expected.txt"));
#if defined(_WIN32)
    if (argc > 2) {
        const std::string command = "cd /d \"" + (folder / "system").string() + "\" && \"" + std::filesystem::path(argv[2]).make_preferred().string() + "\"";
        CHECK_EQ(std::system(command.c_str()), expected);
        real = read_lines(folder / "system" / "report.txt");
    }
#endif
    CHECK(!ours.empty() && ours == real);
    if (ours != real) std::printf("---- recompiled\n%s---- Windows\n%s", ours.c_str(), real.c_str());
    std::printf("report: %d lines\n%d checks, %d failures\n", int(std::count(ours.begin(), ours.end(), '\n')), nue_test::checks(), nue_test::failures());
    std::error_code e;
    std::filesystem::remove_all(folder, e);
    return nue_test::failures() != 0;
}
