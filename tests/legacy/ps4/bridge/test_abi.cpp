// The System V convention both ways, against the registers and the stack; the NIDs; the tables of libraries; the entry of a program.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"

#include <atomic>

using namespace nue::legacy::ps4;

// ---------------------------------------------------------------------------------------------------- names
static_assert(std::string_view(nid_of("sceKernelUsleep")) == "1jfXLRVzisc");             // worked out by the compiler
TEST_CASE(names) {
    static const struct { const char *name, *nid; } kKnown[] = {
        {"printf", "hcuQgD53UxM"}, {"exit", "uMei1W9uyNo"}, {"atexit", "8G2LB+A3rzg"}, {"_init_env", "bzQExy189ZI"}, {"sceKernelGetProcParam", "959qrazPIrg"}, {"__tls_get_addr", "vNe1w4diLCs"},
        {"module_start", "BaOKcng8g88"}, {"module_stop", "KpDMrPHvt3Q"}, {"pthread_create", "OxhIB8LB-PQ"}, {"sceKernelCreateEqueue", "D0OdFMjp46I"}, {"sceVideoOutOpen", "Up36PTk687E"},
        {"sceGnmSubmitCommandBuffers", "zwY0YV91TTI"}, {"sceAudioOutOutput", "QOQtbeDqsT4"}, {"scePadReadState", "YndgXqQVV7c"}, {"sceNetSocket", "Q4qBuN-c0ZM"}};
    for (const auto& k : kKnown) CHECK(std::string_view(nid_of(k.name)) == k.nid);
}

// ---------------------------------------------------------------------------------------------------- arguments
struct Floats { float x, y; };
struct Mixed { double d; uint64_t n; };
struct Large { uint64_t v[3]; };
template <> struct nue::legacy::ps4::Aggregate<Floats> { static constexpr Part parts[2] = {Part::Sse, Part::None}; };
template <> struct nue::legacy::ps4::Aggregate<Mixed> { static constexpr Part parts[2] = {Part::Sse, Part::Integer}; };

static std::string g_seen;
template <class... A> static void see(const char* format, A... a) { char t[256]; std::snprintf(t, sizeof t, format, a...); g_seen += t; }

static uint64_t many(int32_t a, uint8_t b, float c, const char* d, double e, uint64_t f, uint16_t g, int64_t h, bool i, int32_t j) {
    see("%d %u %g %s %g %llu %u %lld %d %d", a, b, double(c), d, e, (unsigned long long)f, g, (long long)h, i, j);
    return 0x1122334455667788ull;
}
static float add(Floats a, Mixed b, Large c, Floats d) { return a.x + a.y + float(b.d) + float(b.n) + float(c.v[2]) + d.x; }
static Large three(uint64_t a) { return {{a, a + 1, a + 2}}; }
static Mixed pair(X64Context& c, uint64_t n) { (void)c; return {0.5, n}; }
static int32_t print(const char* format, VarArgs args) {
    const int32_t a = args.get<int32_t>();             // one statement each: the order matters
    const double b = args.get<double>();
    const char* c = args.get<const char*>();
    int32_t rest[4];
    for (int32_t& n : rest) n = args.get<int32_t>();
    see("%s: %d %g %s %d %d %d %d", format, a, b, c, rest[0], rest[1], rest[2], rest[3]);
    return 5;
}
static int32_t vprint(const char* format, GuestVaList* list) {
    VarArgs args(*list);
    const int32_t a = args.get<int32_t>();
    const double b = args.get<double>();
    const int32_t c = args.get<int32_t>();
    see("%s: %d %g %d", format, a, b, c);
    return 6;
}

TEST_CASE(to_host) {
    X64Context& c = current();
    const uint64_t top = c.r[RSP];
    g_seen.clear();
    CHECK_EQ(call_guest<uint64_t>(c, host<&many>("many"), -1, uint8_t(200), 1.5f, "text", 2.5, uint64_t(1) << 40, uint16_t(7), int64_t(-9), true, -11), 0x1122334455667788ull);
    CHECK_STR(g_seen.c_str(), "-1 200 1.5 text 2.5 1099511627776 7 -9 1 -11");
    CHECK_EQ(c.r[RSP], top);

    // structures: two floats in xmm0, a double in xmm1 with an integer in rdi, a large one on the stack
    c.v[0] = V256{}; c.v[0].f[0] = 1; c.v[0].f[1] = 2; c.v[1] = V256{}; c.v[1].d[0] = 4; c.v[2] = V256{}; c.v[2].f[0] = 64;
    const uint64_t frame = (top - 128 - 24) & ~uint64_t(15);
    const uint64_t large[3] = {0, 0, 16};
    std::memcpy(X64_MEM(frame), large, sizeof large);
    c.r[RDI] = 8;
    c.r[RSP] = frame;
    guest::call(c, host<&add>("add"));
    CHECK_NEAR(c.v[0].f[0], 1 + 2 + 4 + 8 + 16 + 64, 0);
    CHECK_EQ(c.r[RSP], frame);
    c.r[RSP] = top;

    Large result{};
    CHECK(call_guest<Large*>(c, host<&three>("three"), &result, uint64_t(30)) == &result);
    CHECK_EQ(result.v[2], 32);
    call_guest(c, host<&pair>("pair"), uint64_t(77));
    CHECK_NEAR(c.v[0].d[0], 0.5, 0);
    CHECK_EQ(c.r[RAX], 77);
}
TEST_CASE(variadic) {
    X64Context& c = current();
    g_seen.clear();
    CHECK_EQ(call_guest<int32_t>(c, host<&print>("print"), "f", 1, 2.5, "s", 4, 5, 6, 7), 5);         // the last one goes on the stack
    CHECK_STR(g_seen.c_str(), "f: 1 2.5 s 4 5 6 7");
    uint64_t area[22] = {0, 11};
    const double real = 0.25;
    std::memcpy(&area[6], &real, 8);
    uint64_t overflow[1] = {13};
    GuestVaList list{40, 48, reinterpret_cast<uint64_t>(overflow), reinterpret_cast<uint64_t>(area)};
    area[5] = 12;                                      // the last integer register; the next one comes from the stack
    g_seen.clear();
    CHECK_EQ(call_guest<int32_t>(c, host<&vprint>("vprint"), "v", &list), 6);
    CHECK_STR(g_seen.c_str(), "v: 12 0.25 13");
}
TEST_CASE(to_guest) {
    X64Context& c = current();
    const uint64_t sum = guest::function<[](X64Context& g) { g.r[RAX] = g.r[RDI] + g.r[RSI] + g.r[RDX] + g.r[RCX] + g.r[R8] + g.r[R9] + x64_load_plain<uint64_t>(g.r[RSP] + 8) + x64_load_plain<uint64_t>(g.r[RSP] + 16); }>();
    CHECK_EQ(call_guest<int64_t>(c, sum, 1, 2, 3, 4, 5, 6, 7, -100), -72);
    const uint64_t reals = guest::function<[](X64Context& g) { g.v[0].d[0] = g.v[0].d[0] * g.v[1].f[0]; g.r[RAX] = g.r[RAX] == 2 ? 1 : 0; }>();
    CHECK_NEAR(call_guest<double>(c, reals, 1.5, 4.0f), 6.0, 0);
    CHECK_EQ(c.r[RAX], 1);                             // al told how many
}

// ---------------------------------------------------------------------------------------------------- libraries
static int32_t sceTestDone(int32_t v) { return v + 1; }
static int32_t sceTestAccepted() { return 0; }
static uint64_t g_test_data = 99;
static const Export kExports[] = {NUE_PS4_EXPORT(sceTestDone), NUE_PS4_ACCEPTED(sceTestAccepted, "nothing to do"), NUE_PS4_MISSING("sceTestMissing"), NUE_PS4_DATA("sceTestData", g_test_data)};
TEST_CASE(libraries) {
    add_library("libSceTest", "libSceTestModule", kExports, std::size(kExports));
    CHECK(has_module("libSceTestModule.prx") && has_module("libSceTestModule") && !has_module("libSceOther.sprx"));
    CHECK_EQ(guest::import<int32_t>("libSceTest", "sceTestDone", 41), 42);
    CHECK_EQ(*reinterpret_cast<uint64_t*>(guest::address_of("libSceTest", "sceTestData")), 99);
    const Export* e = find_export("libSceTest", nid_of("sceTestAccepted"));
    CHECK(e && e->status == Status::Accepted);
    std::string stopped;
    {
        guest::Stops stops;
        try { guest::import<int32_t>("libSceTest", "sceTestMissing"); } catch (const guest::Stopped& s) { stopped = s.text; }
        CHECK(stopped.find("libSceTest!sceTestMissing is not implemented") != std::string::npos);
        try { guest::import<int32_t>("libSceTest", "sceTestUnheardOf"); } catch (const guest::Stopped& s) { stopped = s.text; }
        CHECK(stopped.find(std::string(std::string_view(nid_of("sceTestUnheardOf")))) != std::string::npos);
    }
    override_import("libSceTest", "sceTestDone", host<&sceTestAccepted>());
    CHECK_EQ(guest::import<int32_t>("libSceTest", "sceTestDone", 41), 0);
}

// ---------------------------------------------------------------------------------------------------- a program's entry
// The smallest title: a program that only works where it was linked, and whose entry returns its code. The process goes on.
static uint64_t eboot_image = 0;
static std::atomic<int> g_code{-1};
static void eboot_main(X64Context& c) {
    const uint64_t* block = reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(c.r[RDI]));
    CHECK(block[0] == 1 && !std::strcmp(reinterpret_cast<const char*>(static_cast<uintptr_t>(block[1])), "/app0/fixed.bin") && block[2] == 0 && block[3] == 0);
    CHECK_EQ(current_thread().stack_high - current_thread().stack_low, 0x30000);
    CHECK_STR(current_thread().name, "main");
    c.r[RAX] = 0x1'0000'0009;                          // an int: the upper half says nothing
    c.r[RSP] += 8;
}
TEST_CASE(entry) {
    const uint64_t place = reserve_range(0, 0x10000, kPage, false);
    release_range(place, 0x10000);
    nue::ps4test::ImageWriter w(nue::ps4test::ImageKind::Fixed, "fixed", {.link_base = place});
    w.function("main", nue::ps4test::Bytes(16, 0x90));
    const nue::ps4test::Bytes file = w.finish().file;
    static const X64Entry functions[] = {{0, &eboot_main}};
    static const uint32_t count = 1;
    static const X64Module code = {functions, &count, &eboot_image, "fixed"};
    std::string error;
    const Module* m = load_module(file.data(), file.size(), {"/app0/fixed.bin", &code}, &error);
    CHECK_STR(error.c_str(), "");
    CHECK(m && m->base == place && eboot_image == place && m->entry == place && m->tls_module == 0);
    CHECK(link_modules(&error));
    CHECK(program_parameters().main_thread_name.empty() && program_parameters().main_thread_priority == 700);
    set_exit_handler([](int c) { g_code = c; });
    TitleOptions options;
    options.stack_bytes = 0x30000;
    CHECK(start_title(options));
    int ended = 0;
    CHECK(wait_title(100'000, &ended));
    CHECK(ended == 9 && g_code == 9);
}

TEST_MAIN_BEGIN
    RUN(names);
    RUN(to_host);
    RUN(variadic);
    RUN(to_guest);
    RUN(libraries);
    RUN(entry);
TEST_MAIN_END
