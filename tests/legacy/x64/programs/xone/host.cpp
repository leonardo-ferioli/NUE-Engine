// host <title | cxx | thrown | missing>: a program of tests/legacy/xone/title, recompiled by nue_x64_recomp, from its entry point on the Xbox One layer. The
// host program of that layer's own test (recompiled.cpp there) stands on another recompiler; this one shows what changes with NUE's: one header,
// nue_legacy/x64/runtime.hpp, which has the unwinder too, and the hook through which RaiseException asks the filters of the title.
#include "nue_legacy/x64/runtime.hpp"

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

void x64_call(X64Context& c, uint64_t target) { xone::bridge::call(c, target); }
void x64_trap(X64Context& c, uint64_t address, const char* why) { xone::trap(c, address, why); }
void x64_cpuid(X64Context& c) { xone::cpuid(c); }
uint64_t x64_rdtsc() { return xone::rdtsc(); }
void x64_syscall(X64Context& c) { xone::trap(c, 0, "a system call: a program for Windows makes none itself"); }
void x64_unhandled(X64Context&, uint32_t code, const char* type, const char* why) {
    xone::fatal("exception %x %s: %s", code, type ? type : "", why);
}

namespace {

std::string read_text(const std::filesystem::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
std::string read_lines(const std::filesystem::path& p) { std::string s = read_text(p); std::erase(s, '\r'); return s; }

const xone::Image* load(const char* file, const X64Module& module) {
    const std::string bytes = read_text(std::filesystem::path(NUE_XONE_TITLE_DIR) / file);
    std::string error;
    const xone::Image* image = xone::load_image(bytes.data(), bytes.size(), {file, module.functions, *module.function_count, module.image}, &error);
    if (image) x64_register(module);
    else std::printf("  FAIL %s\n", error.c_str());
    return image;
}

// `missing` calls a function that no library has: it has to stop there and say which one, and who called.
[[noreturn]] void stopped(const char* text) {
    std::printf("  stopped: %s\n", text);
    std::fflush(nullptr);
    std::_Exit(std::string(text).find("absent.dll!not_there is not implemented (called from missing.exe+") == std::string::npos ? 5 : 0);
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const struct { const char* name; const char* file; const X64Module& module; bool helper; int code; } programs[] = {
        {"title", "title.exe", title_module, true, 123}, {"cxx", "cxx.exe", cxx_module, false, 45}, {"thrown", "thrown.exe", thrown_module, false, 46},
        {"missing", "missing.exe", missing_module, true, 0}};
    const auto* program = std::find_if(std::begin(programs), std::end(programs), [&](const auto& p) { return argc > 1 && std::string(argv[1]) == p.name; });
    if (program == std::end(programs)) { std::printf("host <title | cxx | thrown | missing>\n"); return 2; }
    const std::string name = program->name;

    const auto folder = std::filesystem::temp_directory_path() / ("nue_x64_xone_" + name + "_" + std::to_string(xone::rdtsc()));
    std::filesystem::create_directories(folder);
    xone::SystemConfig config;
    config.context_size = sizeof(X64Context);
    config.drives = {{'G', folder.generic_string() + "/", true}};
    xone::configure(config);
    xone::set_guest_call(&x64_call_guest, &x64_start_guest);
    xone::set_raise_hook(&x64_raise);
    xone::set_exception_hooks({&x64_cxx_throw, [](X64Context& c, xone::CaughtException* out) {
        const X64Caught* e = x64_current_exception(c);
        if (e) *out = {e->code, e->object, e->throw_info, e->image};
        return e != nullptr;
    }, &x64_host_types});
    if (name == "missing") xone::set_fatal_handler(stopped);

    if (program->helper && !load("helper.dll", helper_module)) return 1;
    const xone::Image* title = load(program->file, program->module);
    if (!title) return 1;
    CHECK(xone::start_title(*title));
    int code = 0;
    CHECK(xone::wait_title(30000, &code));
    if (name == "missing") { std::printf("  FAIL the program ended without calling what is missing\n"); return 1; }
    CHECK_EQ(code, program->code);
    const std::string report = read_lines(folder / "report.txt"), expected = read_lines(std::filesystem::path(NUE_XONE_EXPECTED) / (name + "_expected.txt"));
    CHECK(!report.empty() && report == expected);
    if (report != expected) std::printf("---- recompiled\n%s---- Windows\n%s", report.c_str(), expected.c_str());
    else std::printf("Compared with Windows: %d lines of %s\n", int(std::count(report.begin(), report.end(), '\n')), program->file);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
    return nue_test::failures() != 0;
}
