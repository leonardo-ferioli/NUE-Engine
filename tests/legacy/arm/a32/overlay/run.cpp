// The console's side of overlays: the pages where they run are watched, every store there is told to the table, and the table answers with the module whose bytes are in memory.
#include "a32/overlay/code.hpp"

#include "a32/landing/hand.hpp"
#include "ov_one.h"
#include "ov_part.h"
#include "ov_two.h"
#include "resident.h"

using namespace hand;
using namespace overlay_test;

static uint32_t g_stores;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Machine m;
    A32Context& c = m.c;
    m.load(program(argv[1], "resident"), resident_module);
    const A32Module* const modules[] = {&ov_one_module, &ov_two_module, &ov_part_module};
    for (const A32Module* const o : modules) {                              // on the cartridge, not where they run
        const Program p = program(argv[1], o->name);
        CHECK_EQ(o->code_hash, code_hash(p));
        CHECK(o->extents != nullptr && o->overlay == p.overlay);
        CHECK_EQ(p.segments[0].stored_at, uint64_t(kStored + uint32_t(p.overlay) * kStoredEach));
        std::copy(p.segments[0].bytes.begin(), p.segments[0].bytes.end(), m.ram.begin() + std::ptrdiff_t(p.segments[0].stored_at - kRam));
        m.code.attach(*o);
    }
    std::vector<uint8_t*> writes = m.pages;                                 // stores to the overlays' place come to the console
    writes[kPlace >> kA32PageShift] = nullptr;
    c.write_pages = writes.data();
    m.host.write = [](A32Context& g, uint32_t address, uint32_t value, uint32_t bytes) {
        CHECK(address >= kPlace && address - kPlace < kA32PageBytes && bytes == 4);
        std::memcpy(g.read_pages[address >> kA32PageShift] + (address & (kA32PageBytes - 1)), &value, bytes);
        ++g_stores;
        a32_wrote_code(g, address, bytes);
    };
    m.code.compare(&a32_read_pages, &c);

    // play(x, ...) gives what the overlay gives for x in the upper half, and what is at the start of the place gives for 1 in the lower one
    const auto stored = [](uint32_t o) { return kStored + o * kStoredEach; };
    const auto play = [&](uint32_t o, uint32_t x) { return a32_call(c, nullptr, kPlay, {x, stored(o), o == 2 ? kPart : kPlace, o == 2 ? 24u : kBytes}); };
    const auto pair = [](uint32_t high, uint32_t low) { return high << 16 | low; };
    CHECK_EQ(m.code.candidates(kPlace).size(), 2u);
    CHECK(m.code.find(kPlace) == nullptr && m.code.find(kPart) == nullptr);                             // nothing is loaded yet
    for (uint32_t x = 0; x < 100; ++x) {
        CHECK_EQ(play(0, x), pair(2 * x + 1001, 1003));
        CHECK_EQ(a32_call(c, nullptr, kPart), 11u);
        CHECK_EQ(play(1, x), pair(3 * x + 1005, 1008));                     // the same first function, and the other one behind it
        CHECK_EQ(a32_call(c, nullptr, kPart), 22u);
        CHECK_EQ(play(2, x), pair(x + 7000, 1008));                         // over the end of the second, whose beginning stays
        CHECK(m.code.at(kPart + 8).module == &ov_part_module);
        CHECK_EQ(play(0, x), pair(2 * x + 1001, 1003));
        CHECK_EQ(a32_call(c, nullptr, kPart), 11u);
    }
    CHECK_EQ(g_stores, 100 * (3 * kBytes + 24) / 4);

    // code that nobody recompiled
    const uint32_t other = 0xE3A00001;                                      // mov r0, #1 instead of a push
    c.host->write(c, kPlace, other, 4);
    const std::string said = stopped([&] { a32_call(c, nullptr, kPlace, {1}); });
    CHECK(has(said, "2 modules have a function there (ov_two, ov_one)") && has(said, "another overlay is there"));
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
