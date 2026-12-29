// The long functions of compute_make.cpp on random registers: numbers of every kind, and FPSCR in every state.
#include "first/both_ways.hpp"
#include "exact.h"
#include "flags.h"
#include "flow/random.hpp"
#include "quick.h"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::string folder;

// A word as programs have them: any bits, a small number, a single, one at the edge of what a single can be.
uint32_t word(Random& random) {
    switch (random.below(6)) {
        case 0: return random.below(64) - 32;
        case 1: return 0x3F800000u + (random.next() >> 6) - 0x01000000u;
        case 2: return (random.next() & 0x80000000u) | (random.one_in(2) ? 0x7F000000u : 0x00400000u) | (random.next() & 0x00FFFFFFu);
        case 3: { static constexpr uint32_t kEdges[] = {0, 0x80000000u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x3F800000u, 0x7FF00000u, 0x00800000u, 0x7F800000u}; return kEdges[random.below(8)]; }
        default: return random.next();
    }
}

void runs(const char* name, const SPUImage& image, bool compare_fpscr) {
    const std::vector<uint8_t> file = read_file(folder + name + ".elf");
    add_image(image);
    Random random(7);
    for (uint32_t round = 0; round < 60; ++round) {
        auto a = std::make_unique<Side>(true, file), b = std::make_unique<Side>(false, file);
        SPURegister values[128], fpscr;
        for (SPURegister& r : values) for (uint32_t& w : r.u32) w = word(random);
        for (uint32_t& w : fpscr.u32) w = round ? random.next() & 0xF07 : 0;
        std::vector<uint8_t> data(0x14000);
        for (uint8_t& d : data) d = uint8_t(random.next() >> 24);
        for (Side* side : {a.get(), b.get()}) {
            std::memcpy(side->ctx.r, values, sizeof values);
            side->ctx.fpscr = fpscr;
            std::memcpy(side->ls + 0x1E000, data.data(), data.size());
            CHECK_EQ(uint32_t(side->go()), uint32_t(kStopped));
        }
        const int before = nue_test::failures();
        CHECK(same(*a, *b, name, compare_fpscr));
        if (nue_test::failures() != before) break;
    }
}

// The flags of single precision are not kept there: nothing in the program reads them.
TEST_CASE(as_it_comes) { runs("quick", quick_image, false); }
TEST_CASE(with_flags) { runs("flags", flags_image, true); }
TEST_CASE(by_integers) { runs("exact", exact_image, true); }
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    folder = std::string(argv[1]) + "/";
    RUN(as_it_comes);
    RUN(with_flags);
    RUN(by_integers);
    CHECK_EQ(missed_sum(), 0ull);
    say_missed();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
