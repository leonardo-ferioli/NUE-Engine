// Test images for the Game Boy Advance as recompiled programs, on a machine that has its memories and nothing else. An image runs from its entry until it first asks whether the
// picture is being drawn (0x04000004): then its tests are over, and the number of the first one that failed is in a register, 0 when none did.
//
//   run <folder> own | wrong | arm | thumb
#include "a32/roms/own.hpp"
#include "rom_own.h"
#include "rom_wrong.h"
#ifdef NUE_ARM_TEST_ROMS
#include "rom_arm.h"
#include "rom_thumb.h"
#endif

#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_test.h"

using namespace nue::legacy::arm;

static constexpr uint32_t kDisplayControl = 0x04000000, kDisplayStatus = 0x04000004;

struct Machine {
    Program program;
    A32Code code;
    A32Host host = a32_default_host();
    std::vector<uint8_t*> loads = std::vector<uint8_t*>(kA32Pages), stores = std::vector<uint8_t*>(kA32Pages);
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x80000), rom;
    bool over = false;                          // it asked for the picture
    uint32_t display = 0, by_hand = 0;          // by_hand: words that the recompiler refuses and this machine runs
    std::string wrong;
    A32Core core{host};
    A32Context& c = core.c;

    // work RAM 256 KB, internal work RAM 32 KB, colours, picture memory 96 KB, sprites: one after the other in `memory`
    void map(uint32_t address, uint32_t bytes) {
        for (uint32_t at = 0; at < bytes; at += kA32PageBytes, used_ += kA32PageBytes) loads[(address + at) >> kA32PageShift] = stores[(address + at) >> kA32PageShift] = memory.data() + used_;
    }
    bool open(const std::filesystem::path& folder, const A32Module& module) {
        std::string error;
        CHECK(load(folder / module.name, program, &error));
        CHECK_EQ(module.code_hash, code_hash(program));
        if (nue_test::failures()) return false;
        map(0x02000000, 0x40000);
        map(0x03000000, 0x8000);
        map(0x05000000, 0x4000);
        map(0x06000000, 0x18000);
        map(0x07000000, 0x4000);
        rom = program.segments.at(0).bytes;
        rom.resize((rom.size() + kA32PageBytes - 1) / kA32PageBytes * kA32PageBytes);
        for (uint32_t at = 0; at < rom.size(); at += kA32PageBytes) loads[(roms::kRom + at) >> kA32PageShift] = rom.data() + at;
        code.attach(module);
        c.read_pages = loads.data();
        c.write_pages = stores.data();
        c.code = &code;
        c.user = this;
        c.r[13] = 0x03007F00;
        host.read = [](A32Context& g, uint32_t address, uint32_t) -> uint32_t {
            if (address != kDisplayStatus) return 0;                            // nothing is there: one test looks at 0x80000000 and only at what its base becomes
            of(g).over = true;
            a32_leave(g);
            g.budget = 0;                                                       // the loop that waits ends at its next turn
            return 0;
        };
        host.write = [](A32Context& g, uint32_t address, uint32_t value, uint32_t bytes) {
            if (address == kDisplayControl) of(g).display = value;
            else of(g).fail("a store of %u bytes at %08x", bytes, address);
        };
        host.miss = [](A32Context& g, uint8_t*, uint32_t key) { of(g).fail("no function at %08x, where the image goes from %08x", key, g.r[14]); };
        host.stop = [](A32Context& g, A32Stop why, uint32_t address, uint32_t what) {
            if (why != A32Stop::Undefined || !of(g).refused(address, what)) of(g).fail("a stop at %08x: %08x", address, what);
        };
        return true;
    }
    static Machine& of(A32Context& g) { return *static_cast<Machine*>(g.user); }
    void fail(const char* format, uint32_t a, uint32_t b) {
        char text[128];
        std::snprintf(text, sizeof text, format, a, b);
        if (wrong.empty()) wrong = text;
        a32_leave(c);
        c.budget = 0;
    }

    // What the ARM7TDMI does with the words that the decoder refuses (rom.hpp). It goes on at c.r[15], where the function of the word returns to.
    bool refused(uint32_t address, uint32_t w) {
        constexpr A32Memory kPages = A32Memory::Pages;
        ++by_hand;
        if (!(w >> 16) && roms::thumb_block_of_nothing(w)) {                    // ldm rb!, {} and stm rb!, {}: pc alone, and the base moves as if all sixteen were there
            uint32_t& base = c.r[w >> 8 & 7];
            const uint32_t at = base;
            base += 0x40;
            if (w & roms::kThumbLoads) c.r[15] = a32_ld32<kPages>(c, nullptr, at) | 1;
            else { a32_st32<kPages>(c, nullptr, at, address + 6); c.r[15] = (address + 2) | 1; }
            return true;
        }
        c.r[15] = address + 4;
        if (roms::block_of_nothing(w)) {
            uint32_t& base = c.r[w >> 16 & 15];
            const bool up = w >> 23 & 1, before = w >> 24 & 1;
            const uint32_t at = up ? base + (before ? 4 : 0) : base - (before ? 0x40 : 0x3C);
            if (w >> 21 & 1) base = up ? base + 0x40 : base - 0x40;
            if (w & roms::kLoads) c.r[15] = a32_ld32<kPages>(c, nullptr, at) & ~3u;
            else a32_st32<kPages>(c, nullptr, at, address + 12);
            return true;
        }
        if (!roms::comparison_with_pc(w)) return false;
        a32_set_status(c, a32_saved_status(c), 15);                             // cmpp: the saved status register comes back and nothing goes to pc
        return true;
    }
private:
    uint32_t used_ = 0;
};

// `by_hand`: how many of the refused words lie on the image's way. The last tests have most of them, so the number says that the run came to its end.
static int run(const std::filesystem::path& folder, const A32Module& module, uint32_t in, uint32_t expected, uint32_t by_hand) {
    Machine m;
    if (!m.open(folder, module)) return 1;
    CHECK(!a32_run(m.c, nullptr, roms::kRom, kA32HostKey));                     // it never comes back
    if (!m.wrong.empty()) std::printf("  %s\n", m.wrong.c_str());
    CHECK(m.wrong.empty());
    CHECK(m.over);
    CHECK_EQ(m.display, 0x404u);                                                // the first thing that each image does
    std::printf("%s: the first test that failed is %u (0: none), %u words run by hand\n", module.name, m.c.r[in], m.by_hand);
    CHECK_EQ(m.c.r[in], expected);
    CHECK_EQ(m.by_hand, by_hand);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argv[2];
    if (which == "own") return run(argv[1], rom_own_module, 12, 0, 9);
    if (which == "wrong") return run(argv[1], rom_wrong_module, 12, roms::kOwnTests, 9);
#ifdef NUE_ARM_TEST_ROMS
    if (which == "arm") return run(argv[1], rom_arm_module, 12, 0, 7);
    if (which == "thumb") return run(argv[1], rom_thumb_module, 7, 0, 2);
#endif
    std::printf("skipped: %s.gba of gba-tests was not there when CMake ran. fetch.cmake beside this file gets both, and NUE_ARM_TEST_ROMS names their folder\n", which.c_str());
    return 77;
}
