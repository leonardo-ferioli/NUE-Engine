#include "flat.h"
#include "rom.h"

#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::arm;

static std::filesystem::path g_folder;
static uint32_t g_svc, g_svc_next;

static Program program(const char* name) {
    Program p;
    std::string error;
    CHECK(load(g_folder / name, p, &error));
    return p;
}
static uint32_t at(const Program& p, const char* name) {
    for (const Function& f : p.functions) if (f.name == name) return uint32_t(f.address);
    return 0;
}

TEST_CASE(paged) {
    const Program p = program("rom");
    CHECK_EQ(rom_module.code_hash, code_hash(p));
    CHECK(rom_module.extents != nullptr && rom_module.isa == Isa::V4T);
    std::vector<uint8_t> image(kA32PageBytes), ram(kA32PageBytes);
    std::copy(p.segments[0].bytes.begin(), p.segments[0].bytes.end(), image.begin());
    std::vector<uint8_t*> reads(kA32Pages), writes(kA32Pages);
    reads[0x08000000 >> kA32PageShift] = image.data();
    for (uint32_t a = 0x03000000; a < 0x04000000; a += kA32PageBytes) reads[a >> kA32PageShift] = writes[a >> kA32PageShift] = ram.data();     // repeated

    A32Code code;
    code.attach(rom_module);
    A32Host host = a32_default_host();
    host.svc = [](A32Context& c, uint8_t*, uint32_t number) { g_svc = number; g_svc_next = c.r[15]; };
    A32Core core(host);
    A32Context& c = core.c;
    c.code = &code;
    c.read_pages = reads.data();
    c.write_pages = writes.data();
    c.r[13] = 0x03003F00;
    c.r[4] = 44;
    c.budget = 5;                                   // the loop asks for more on the way
    a32_call(c, nullptr, uint32_t(p.entry), {0x03000100});
    uint32_t out[2];
    std::memcpy(out, ram.data() + 0x100, sizeof out);
    CHECK_EQ(out[0], 110u);
    CHECK_EQ(out[1], 30u);
    CHECK_EQ(g_svc, 0x060000u);
    CHECK_EQ(g_svc_next, 0x08000028u);
    CHECK_EQ(c.r[4], 44u);
    CHECK_EQ(c.r[13], 0x03003F00u);
    CHECK_EQ(c.depth, 0u);
    CHECK(c.budget > 5);
}

TEST_CASE(flat_memory) {
    const Program p = program("flat");
    ArenaConfig config;
    config.arena_size = 0x40000000;
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x30000000;
    const std::unique_ptr<ArenaMemory> memory = ArenaMemory::create(config);
    CHECK(memory != nullptr);
    if (!memory) return;
    CHECK_EQ(memory->commit(0x0FFF0000, 0x10000, kPageReadWrite), NUE_OK);
    A32Code code;
    code.attach(flat_module);
    A32Core core;
    A32Context& c = core.c;
    c.code = &code;
    c.r[13] = 0x0FFFFF00;
    c.tls = 0x1FF82000;
    CHECK_EQ(a32_call(c, memory->base(), at(p, "add"), {40, 2}), 42u);
    CHECK_EQ(a32_call(c, memory->base(), at(p, "thread_pointer")), 0x1FF82000u);
    CHECK_EQ(a32_call(c, memory->base(), at(p, "apply"), {at(p, "add"), 30, 11}), 42u);
    // a host function where the guest expects one of its own
    code.set(0x00300000, [](A32Context& g, uint8_t*) { g.r[0] = g.r[0] * g.r[1]; g.r[15] = g.r[14]; });
    a32_forget(c);
    CHECK_EQ(a32_call(c, memory->base(), at(p, "apply"), {0x00300000, 6, 7}), 43u);
    CHECK_EQ(c.r[13], 0x0FFFFF00u);
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_folder = argv[1];
    RUN(paged);
    RUN(flat_memory);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
