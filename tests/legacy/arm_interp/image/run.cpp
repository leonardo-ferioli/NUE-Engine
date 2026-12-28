// Test images for the Game Boy Advance, interpreted from the first instruction on: no function has a translation. An image is over when it first asks whether the picture is being drawn
// (0x04000004), and then the number of the first test that failed is in a register, 0 when none did. The recompiler refuses nine words of them; here the processor's own behaviour
// is in the interpreter.
#include "a32/roms/own.hpp"

#include "nue_legacy/arm_interp/interp.hpp"
#include "nue_test.h"

#include <fstream>
#include <iterator>

using namespace nue::legacy::arm;

namespace {

struct Machine {
    std::vector<uint8_t> rom, memory = std::vector<uint8_t>(0x80000);
    std::vector<uint8_t*> loads = std::vector<uint8_t*>(kA32Pages), stores = std::vector<uint8_t*>(kA32Pages);
    A32Code code;
    A32Host host = a32_default_host();
    A32Core core{host};
    A32Context& c = core.c;
    bool over = false;
    int strange = 0;
    uint32_t display = 0;

    static Machine& of(A32Context& g) { return *static_cast<Machine*>(g.user); }
    explicit Machine(std::vector<uint8_t> image) : rom(std::move(image)) {
        rom.resize((rom.size() + kA32PageBytes - 1) / kA32PageBytes * kA32PageBytes);
        for (uint32_t at = 0; at < rom.size(); at += kA32PageBytes) loads[(roms::kRom + at) >> kA32PageShift] = rom.data() + at;
        uint32_t used = 0;
        const struct { uint32_t address, bytes; } kMemories[] = {{0x02000000, 0x40000}, {0x03000000, 0x8000}, {0x05000000, 0x4000}, {0x06000000, 0x18000}, {0x07000000, 0x4000}};
        for (const auto& m : kMemories)
            for (uint32_t at = 0; at < m.bytes; at += kA32PageBytes, used += kA32PageBytes) loads[(m.address + at) >> kA32PageShift] = stores[(m.address + at) >> kA32PageShift] = memory.data() + used;
        c.read_pages = loads.data();
        c.write_pages = stores.data();
        c.code = &code;
        c.user = this;
        c.r[13] = 0x03007F00;
        host.miss = &a32_interpret_miss<Isa::V4T>;
        host.read = [](A32Context& g, uint32_t address, uint32_t) -> uint32_t {
            if (address != 0x04000004) return 0;
            of(g).over = true;
            a32_leave(g);
            g.budget = 0;
            return 0;
        };
        host.write = [](A32Context& g, uint32_t address, uint32_t value, uint32_t) { if (address == 0x04000000) of(g).display = value; else ++of(g).strange; };
    }
    uint32_t run(uint32_t result) {
        CHECK(!a32_run(c, nullptr, roms::kRom, kA32HostKey));                   // it never comes back
        CHECK(over && c.depth == 0);
        CHECK_EQ(display, 0x404u);                                              // the first thing that each image does
        CHECK_EQ(strange, 0);
        return c.r[result];
    }
};

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK_EQ(Machine(roms::own(false)).run(12), 0u);
    CHECK_EQ(Machine(roms::own(true)).run(12), roms::kOwnTests);                // the image says so when something is wrong
#ifdef NUE_ARM_TEST_ROMS
    for (const char* const name : {"arm", "thumb"}) {
        std::ifstream in(std::string(NUE_ARM_TEST_ROMS) + "/" + name + ".gba", std::ios::binary);
        std::vector<uint8_t> image{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        CHECK(!image.empty());
        if (image.empty()) continue;
        const uint32_t failed = Machine(std::move(image)).run(name[0] == 'a' ? 12 : 7);
        std::printf("%s.gba: the first test that failed is %u (0: none)\n", name, failed);
        CHECK_EQ(failed, 0u);
    }
#else
    std::printf("arm.gba and thumb.gba of gba-tests were not there when CMake ran: only the image of our own\n");
#endif
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
