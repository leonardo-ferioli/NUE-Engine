// The random programs of maze_make.cpp on random numbers, recompiled and interpreted.
#include "first/both_ways.hpp"
#include "flow/random.hpp"
#include "maze0.h"
#include "maze1.h"
#include "maze2.h"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const SPUImage* const images[] = {&maze0_image, &maze1_image, &maze2_image};
    for (const SPUImage* image : images) {
        add_image(*image);
        const std::vector<uint8_t> file = read_file(std::string(argv[1]) + "/" + image->name + ".elf");
        size_t asked = 0, interrupts = 0, whole = 0;
        for (uint32_t round = 0; round < 150; ++round) {
            auto a = std::make_unique<Side>(true, file), b = std::make_unique<Side>(false, file);
            for (Side* side : {a.get(), b.get()}) {
                Random random(round + 1);
                for (uint32_t r = 2; r < 128; ++r) for (uint32_t& w : side->ctx.r[r].u32) w = random.one_in(3) ? random.below(4) : random.next();
                spu_preferred(side->ctx.r[86], round % 3 == 0);
                spu_preferred(side->ctx.r[90], 0);
                for (uint32_t at = 0x10000; at < 0x20000; ++at) side->ls[at] = uint8_t(random.next() >> 24);
                side->console.go_on_below = 0x80;
                side->console.answer = [random](SPUContext&, uint32_t) mutable { return random.next(); };
                side->console.take = [side](SPUContext& ctx, uint32_t, uint32_t value) { if (value % 2 == 0 && ctx.interrupts) side->console.waiting = true; };
                // The stops with 0x90 leave run(), as those do that a console has no answer to at once.
                for (int n = 0; n < 5000; ++n) if (side->go() != kStopped || side->console.asked.back().number == 0x100) break;
            }
            const std::string what = std::string(image->name) + ", round " + std::to_string(round);
            CHECK(same(*a, *b, what.c_str(), false));
            CHECK_EQ(missed_sum(), 0ull);
            if (nue_test::failures()) return say_missed(), 1;
            asked += a->console.asked.size();
            interrupts += a->word(90);
            whole += a->ctx.leave == kStopped;
        }
        std::printf("%s: %zu questions to the host, %zu interrupts, %zu of 150 to the end\n", image->name, asked, interrupts, whole);
        CHECK(asked > 0 && interrupts > 0);
        CHECK(whole > 100);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
