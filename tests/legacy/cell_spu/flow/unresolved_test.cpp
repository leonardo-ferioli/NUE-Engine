// A program with places that nobody can translate: it does there what it does in the interpreter.
#include "first/both_ways.hpp"
#include "guest.h"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    add_image(guest_image);
    const std::vector<uint8_t> file = read_file(std::string(argv[1]) + "/guest.elf");
    for (uint32_t which = 0; which < 7; ++which) {
        auto a = std::make_unique<Side>(true, file), b = std::make_unique<Side>(false, file);
        for (Side* side : {a.get(), b.get()}) {
            // At the places that are not in the file: a stop that the host answers, and a function that comes back.
            for (const uint32_t at : {0x1F000u, 0x1F004u}) std::memcpy(side->ls + at, at % 8 ? "\x35\x00\x00\x00" : "\x00\x00\x01\x00", 4);
            spu_preferred(side->ctx.r[3], which);
            side->go();
        }
        CHECK(same(*a, *b, std::to_string(which).c_str()));
        const Asked& last = a->console.asked.back();
        const bool illegal = which == 0 || which == 2 || which == 3;
        CHECK_EQ(last.what, illegal ? 'i' : 's');
        CHECK_EQ(a->ctx.leave, uint32_t(illegal ? kEnded : kStopped));
        if (which < 6) CHECK_EQ(a->word(10), which == 4 ? 11u : which + (which == 5 ? 2 : 1));
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
