#include "guest.h"

#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_test.h"

using namespace nue::legacy::arm;

static std::filesystem::path g_folder;
static uint32_t g_svc;

static uint64_t largest(uint64_t a, uint64_t b) { return a > b ? a : b; }

TEST_CASE(everything) {
    Program p;
    std::string error;
    CHECK(load(g_folder / "guest", p, &error));
    CHECK_EQ(guest_module.code_hash, code_hash(p));
    CHECK_EQ(guest_module.id_bytes, 4u);
    alignas(4096) static uint8_t image[0x1000];
    std::copy(p.segments[0].bytes.begin(), p.segments[0].bytes.end(), image);
    const uint64_t base = uint64_t(reinterpret_cast<uintptr_t>(image));
    const auto at = [&](const char* name) { for (const Function& f : p.functions) if (f.name == name) return base + f.address; return uint64_t(0); };

    A64Code code;
    code.attach(guest_module, base);
    CHECK_EQ(guest_image, base);
    A64Host host = a64_default_host();
    host.svc = [](A64Context& c, uint32_t number) { g_svc = number; c.x[0] = 0; };
    A64Context c;
    a64_clear(c, host, code);
    alignas(16) static uint8_t stack[65536];
    c.x[31] = uint64_t(reinterpret_cast<uintptr_t>(stack + sizeof stack - 64));
    const uint64_t sp = c.x[31];

    const uint64_t list[] = {5, 40, 3};
    CHECK_EQ(a64_call<uint64_t>(c, at("add"), 40, 2), 42u);
    CHECK_EQ(a64_call<uint64_t>(c, at("sum"), list, 3), 48u);
    const uint64_t host_address = 0x7F00000000;
    code.set(host_address, a64_host<&largest>);
    CHECK_EQ(a64_call<uint64_t>(c, at("fold"), list, 3, host_address), 40u);
    CHECK_EQ(a64_call<int32_t>(c, at("ask")), 0);
    CHECK_EQ(g_svc, 0x27u);
    c.tpidrro = 0x1234;
    CHECK_EQ(a64_call<uint64_t>(c, at("block")), 0x1234u);
    CHECK_EQ(a64_call<uint64_t>(c, at("narrow")), 0xFFFFFFFEu);
    CHECK_EQ(c.x[31], sp);
    const std::string described = code.describe(at("fold"));
    CHECK_STR(described.c_str(), "guest+0x10");
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_folder = argv[1];
    RUN(everything);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
