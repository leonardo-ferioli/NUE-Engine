// A guest of nue_spu_guest_test() and a program that nue_spu_translate() put beside it, in one local store.
#include "first/both_ways.hpp"
#include "guest.h"
#include "helper.h"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    add_image(guest_image);
    add_image(helper_image);
    const std::string folder = std::string(argv[1]) + "/";
    const auto side = std::make_unique<Side>(true, read_file(folder + "guest.elf"));
    const uint32_t helper = load_elf(side->ls, read_file(folder + "helper.elf"));
    spu_preferred(side->ctx.r[3], 20);
    CHECK_EQ(uint32_t(side->go()), uint32_t(kStopped));
    side->ctx.pc = helper;
    CHECK_EQ(uint32_t(side->go()), uint32_t(kStopped));
    CHECK_EQ(side->word(3), 42u);
    CHECK_EQ(side->console.asked.back().number, 0x102u);
    CHECK_EQ(missed_sum(), 0ull);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
