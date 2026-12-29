// run_program <image> <compute | long_double | jumps | cxx>: one part of the programs of this folder, first as this machine's compiler has it, then recompiled
// from the console's file, as the recompiler writes by default (`plain`) and with --fast. The reports must be equal, line by line.
#include "support/host.hpp"

#include "loaded_image.hpp"
#include "nue_test.h"

#include "fast.h"
#include "plain.h"

#include <algorithm>
#include <chrono>
#include <vector>

using namespace nue::legacy;
using nue::x64test::Guest;
using nue::x64test::LoadedImage;
using nue::x64test::Trap;

// ---------------------------------------------------------------------------------------------------- the programs of this machine
extern "C" {
void compute_main(uint64_t seed);
void jump_main(uint64_t seed);
void cxx_main(uint64_t seed);
void cxx_host_main(uint64_t seed);
#if defined(__x86_64__) && !defined(_WIN32)
void long_double_main(uint64_t seed);
#endif
}

namespace {

constexpr uint64_t kSeed = 0x0123456789ABCDEF;                     // long_double.py has it too
struct Line { std::string name; uint64_t value; };
using Report = std::vector<Line>;
Report* g_report = nullptr;
x64::Abi g_abi = x64::Abi::SysV;
int g_host_objects = 0;
struct HostObject { HostObject() { ++g_host_objects; } ~HostObject() { --g_host_objects; } };

const Report kLongDouble = {
#include "long_double_expected.inc"
};

}  // namespace

extern "C" void put(const char* name, uint64_t value) { g_report->push_back({name, value}); }
extern "C" void call_host(void (*function)(uint64_t), uint64_t argument) { HostObject here; function(argument); }

namespace {

// ---------------------------------------------------------------------------------------------------- the host of the recompiled ones
// What the calling convention lets a function change, a function of the host does change.
void leave(X64Context& c, uint64_t result = 0xDEAD0000DEAD0000) {
    const bool windows = g_abi == x64::Abi::Win64;
    for (const unsigned r : {x64::RCX, x64::RDX, x64::R8, x64::R9, x64::R10, x64::R11}) c.r[r] = 0xBAD0BAD0BAD0BAD0 + r;
    if (!windows) c.r[x64::RSI] = c.r[x64::RDI] = 0xBAD1BAD1BAD1BAD1;
    for (unsigned v = 0; v < 16; ++v) for (unsigned q = windows && v > 5 ? 2 : 0; q < 4; ++q) c.v[v].q[q] = 0x7FF4BAD2BAD2BAD2;
    c.cf = c.zf = c.sf = c.of = c.pf = c.af = 1;
    c.r[x64::RAX] = result;
    c.r[x64::RSP] += 8;
}
void guest_put(X64Context& c) {
    const bool windows = g_abi == x64::Abi::Win64;
    put(reinterpret_cast<const char*>(c.r[windows ? x64::RCX : x64::RDI]), c.r[windows ? x64::RDX : x64::RSI]);
    leave(c);
}
void guest_call_host(X64Context& c) {                              // only the Windows dialect asks for it
    HostObject here;
    const uint64_t function = c.r[x64::RCX], argument = c.r[x64::RDX];
    x64_call_guest(c, function, &argument, 1);
    leave(c);
}
void guest_throw(X64Context& c) { x64_cxx_throw(c, c.r[x64::RCX], c.r[x64::RDX]); }
void guest_handler(X64Context&) { x64::fatal("__CxxFrameHandler3 was called: it is only a name that the unwind data mentions"); }

struct Translation { const char* name; const X64Module& module; LoadedImage image; };
Translation g_translations[] = {{"plain", plain_module, {}}, {"--fast", fast_module, {}}};
double g_milliseconds = 0;                                         // of the last run

Report native(void (*program)(uint64_t)) {
    Report r;
    g_report = &r;
    const auto start = std::chrono::steady_clock::now();
    program(kSeed);
    g_milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return r;
}
Report recompiled(const Translation& t, const char* program) {
    Report r;
    g_report = &r;
    const uint64_t entry = t.image.address_of(program);
    if (!entry) { std::printf("  the image has no %s\n", program); return r; }
    Guest guest(t.image.abi());
    const X64Context before = guest.c;
    x64::HostFloatMode mode;
    x64::apply_mxcsr(guest.c.mxcsr);
    const auto start = std::chrono::steady_clock::now();
    try {
        if (g_abi == x64::Abi::Win64) x64_start_guest(guest.c, entry, &kSeed, 1);
        else guest.call(entry, kSeed);
    } catch (const Trap& trap) {
        char where[96];
        std::printf("  %s, %s: stopped at %s: %s\n", program, t.name, x64::describe(trap.address, where, sizeof where), trap.why.c_str());
        ++nue_test::failures();
    } catch (const X64Resume& resume) {
        char where[96];
        std::printf("  %s, %s: nobody goes on at %s\n", program, t.name, x64::describe(resume.target, where, sizeof where));
        ++nue_test::failures();
    }
    g_milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    // What a function has to give back, the program gave back.
    for (const unsigned n : {x64::RBX, x64::RBP, x64::RSP, x64::R12, x64::R13, x64::R14, x64::R15}) CHECK_EQ(guest.c.r[n], before.r[n]);
    CHECK_EQ(guest.c.ftag, 0);
    CHECK_EQ(guest.c.df, 0);
    return r;
}

void compare(const char* translation, const Report& expected, const Report& report) {
    int wrong = 0;
    for (size_t i = 0; i < expected.size() || i < report.size(); ++i) {
        const Line none{"(nothing)", 0};
        const Line &a = i < expected.size() ? expected[i] : none, &b = i < report.size() ? report[i] : none;
        nue_test::checks()++;
        if (a.name == b.name && a.value == b.value) continue;
        nue_test::failures()++;
        if (++wrong <= 12)
            std::printf("  FAIL %s: %s 0x%llx, and expected was %s 0x%llx\n", translation, b.name.c_str(), static_cast<unsigned long long>(b.value),
                        a.name.c_str(), static_cast<unsigned long long>(a.value));
    }
}

// One program, by its export. The line it prints is one that legacy-x64.yml looks for in the log of the tests.
void check(const char* name, void (*program)(uint64_t)) {
    const Report expected = native(program);
    CHECK(!expected.empty());
    double times[3] = {1e9, 1e9, 1e9};                             // the shortest of three runs each
    for (int run = 0; run < 3; ++run) {
        compare("this machine", expected, native(program));
        times[0] = std::min(times[0], g_milliseconds);
        for (int t = 0; t < 2; ++t) {
            compare(g_translations[t].name, expected, recompiled(g_translations[t], name));
            times[t + 1] = std::min(times[t + 1], g_milliseconds);
        }
    }
    std::printf("Compared with this machine's own code, %zu lines of %s of %s: %.2f ms; recompiled %.2f ms, %.2f times as long; --fast %.2f ms, %.2f times\n",
                expected.size(), name, NUE_X64_PROGRAMS, times[0], times[1], times[1] / times[0], times[2], times[2] / times[0]);
}

// From the first to the last generated function in this program: what the C++ of the guest has become. One source file, so they lie next to each other.
uint64_t host_code_bytes(const X64Module& module) {
    uint64_t low = ~uint64_t(0), high = 0;
    for (uint32_t i = 0; i < *module.function_count; ++i) {
        const uint64_t at = reinterpret_cast<uint64_t>(module.functions[i].function);
        low = std::min(low, at);
        high = std::max(high, at);
    }
    return high > low ? high - low : 0;
}
TEST_CASE(compute) {
    check("compute_main", &compute_main);
    const auto kilobytes = [](const Translation& t) { return static_cast<unsigned long long>((host_code_bytes(t.module) + 512) / 1024); };
    std::printf("Compared with this machine's own code, size: %u functions of %s are %llu KB here, with --fast %llu KB\n",
                *g_translations[0].module.function_count, NUE_X64_PROGRAMS, kilobytes(g_translations[0]), kilobytes(g_translations[1]));
}
TEST_CASE(jumps) { check("jump_main", &jump_main); }
TEST_CASE(cxx) {
    check("cxx_main", &cxx_main);
    if (g_abi != x64::Abi::Win64) return;
    check("cxx_host_main", &cxx_host_main);
    CHECK_EQ(g_host_objects, 0);
}
TEST_CASE(long_double) {
#if defined(__x86_64__) && !defined(_WIN32)
    compare("this machine", kLongDouble, native(&long_double_main));                                    // is the table right?
#endif
    for (const Translation& t : g_translations) compare(t.name, kLongDouble, recompiled(t, "long_double_main"));
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    if (argc != 3) { std::printf("run_program <image> <compute | long_double | jumps | cxx>\n"); return 2; }
    const std::map<std::string, uint64_t> imports = {
        {"put", x64::add_host(&guest_put, "put")}, {"call_host", x64::add_host(&guest_call_host, "call_host")},
        {"_CxxThrowException", x64::add_host(&guest_throw, "_CxxThrowException")}, {"__CxxFrameHandler3", x64::add_host(&guest_handler, "__CxxFrameHandler3")}};
    for (Translation& t : g_translations) if (!t.image.load(argv[1], t.module, imports)) return 1;
    g_abi = g_translations[0].image.abi();
    const std::string part = argv[2];
    if (part == "compute") RUN(compute);
    else if (part == "long_double") RUN(long_double);
    else if (part == "jumps") RUN(jumps);
    else if (part == "cxx") RUN(cxx);
    else { std::printf("there is no part %s\n", argv[2]); return 2; }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
